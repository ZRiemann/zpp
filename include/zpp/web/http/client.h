#pragma once

#include <string_view>
#include <system_error>
#include <zpp/web/http/defs.h>

NSB_HTTP
class client {
public:
  client();
  virtual ~client() noexcept;

  virtual std::error_code verbose(bool enabled);
  virtual std::error_code set_url(std::string_view url);
  virtual std::error_code perform();

public: // callbacks
  /// Returns the consumed byte count. A different count aborts the transfer.
  /// The data is borrowed for this call.
  virtual std::size_t on_write(char *data, std::size_t size, std::size_t count);

  /// Reports transfer progress in bytes. Return zero to continue or nonzero to
  /// abort. A total of zero may indicate an unknown size.
  virtual int on_progress(std::size_t download_total, std::size_t download_now,
                          std::size_t upload_total, std::size_t upload_now);
};
NSE_HTTP
