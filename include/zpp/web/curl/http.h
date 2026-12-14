#pragma once

#include <zpp/web/curl/easy.h>
#include <zpp/web/http/client.h>

NSB_CURL

/**
 * Adapts a libcurl easy handle to the synchronous HTTP client interface.
 * @pre A curl::global instance must outlive this client.
 * @note Serialize calls on the client. Callbacks run on the transfer thread
 * and must not reenter the client. Exceptions from on_write() and
 * on_progress() abort the transfer and are reported by perform() as errors.
 */
class http : public z::web::http::client {
public:
  /// Acquires the handle and installs callbacks. Throws std::system_error on
  /// native setup failure.
  http();

  /// Releases the transfer handle.
  ~http() noexcept override;

  /// Enables or disables libcurl's verbose output for this handle.
  std::error_code verbose(bool enabled) noexcept override;

  /// Copies the URL for subsequent transfers. Rejects empty input and NULs.
  std::error_code set_url(std::string_view url) noexcept override;

  /// Runs a synchronous transfer. HTTP error statuses are valid responses.
  std::error_code perform() noexcept override;

public: // callbacks
  /// Consumes and logs the byte count without retaining the body.
  std::size_t on_write(char *data, std::size_t size,
                       std::size_t count) override;

  /**
   * Logs upload and download progress and continues the transfer.
   * The adapter forwards a progress sample only when at least one value
   * differs from the previous sample.
   */
  int on_progress(std::size_t download_total, std::size_t download_now,
                  std::size_t upload_total, std::size_t upload_now) override;

private:
  static int do_progress(void *context, curl_off_t download_total,
                         curl_off_t download_now, curl_off_t upload_total,
                         curl_off_t upload_now) noexcept;
  static std::size_t do_write(char *data, std::size_t size, std::size_t count,
                              void *context) noexcept;

  easy easy_;

  // Last forwarded progress values. The initial -1 values are outside the
  // accepted byte-count range, so the first valid sample is forwarded.
  curl_off_t download_total_{-1};
  curl_off_t download_now_{-1};
  curl_off_t upload_total_{-1};
  curl_off_t upload_now_{-1};
};

NSE_CURL
