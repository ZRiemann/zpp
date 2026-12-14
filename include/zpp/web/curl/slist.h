#pragma once

#include <zpp/web/curl/defs.h>

#include <curl/curl.h>

NSB_CURL

/// Owns a libcurl string list. Keep the list alive while a handle borrows it.
class slist {
public:
  /// Constructs an empty list.
  slist() noexcept = default;
  /// Frees all owned nodes and strings.
  ~slist() noexcept;

  slist(const slist &) = delete;
  slist &operator=(const slist &) = delete;

  /// Takes ownership and leaves the source empty.
  slist(slist &&other) noexcept;
  /// Replaces the owned list, leaving a distinct source empty.
  slist &operator=(slist &&other) noexcept;

  /**
   * Appends a copy of a null-terminated string. Failure preserves the list.
   * @return CURLE_OK, CURLE_BAD_FUNCTION_ARGUMENT for a null pointer,
   * or CURLE_OUT_OF_MEMORY on allocation failure.
   */
  [[nodiscard]] CURLcode append(const char *value) noexcept;

  /// Borrows the head pointer, or null for an empty list.
  [[nodiscard]] curl_slist *get() const noexcept;
  /// Transfers ownership to the caller, who must arrange curl_slist_free_all().
  [[nodiscard]] curl_slist *release() noexcept;
  /// Reports whether the list contains no nodes.
  [[nodiscard]] bool empty() const noexcept;

  /// Frees all nodes and leaves the list empty.
  void clear() noexcept;

private:
  curl_slist *head_{nullptr};
};

NSE_CURL
