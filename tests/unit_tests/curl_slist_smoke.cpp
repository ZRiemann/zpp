#include <zpp/web/curl/slist.h>

#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {

using z::web::curl::slist;

template <typename T>
concept header_source = requires(z::web::curl::easy &transfer, T &&headers) {
  transfer.set_headers(std::forward<T>(headers));
};

static_assert(header_source<slist &> && header_source<const slist &>);
static_assert(!header_source<slist> && !header_source<const slist>);

static_assert(!std::is_copy_constructible_v<slist>);
static_assert(!std::is_copy_assignable_v<slist>);
static_assert(std::is_nothrow_move_constructible_v<slist>);
static_assert(std::is_nothrow_move_assignable_v<slist>);

void require(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void check_ownership() {
  slist list;
  require(list.empty() && !list.get() && !list.release(),
          "Expected empty list");
  char value[] = "first";
  require(list.append(value) == CURLE_OK, "First append failed");
  value[0] = 'X';
  auto *head = list.get();
  require(head && std::string_view{head->data} == "first", "Value not copied");
  require(list.append(nullptr) == CURLE_BAD_FUNCTION_ARGUMENT &&
              list.get() == head && !head->next,
          "Rejected append changed the list");
  require(list.append("") == CURLE_OK && list.get() == head && head->next &&
              std::string_view{head->next->data}.empty() && !head->next->next,
          "Empty string was not appended in order");

  slist moved{std::move(list)};
  require(list.empty() && moved.get() == head, "Move construction failed");
  require(list.append("replace me") == CURLE_OK, "Moved-from list unusable");
  list = std::move(moved);
  require(moved.empty() && list.get() == head, "Move assignment failed");
  auto &alias = list;
  list = std::move(alias);
  require(list.get() == head, "Self-move lost ownership");

  const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> released{
      list.release(), curl_slist_free_all};
  require(list.empty() && released.get() == head, "Release failed");
  require(list.append("reuse") == CURLE_OK, "Reuse after release failed");
  list.clear();
  list.clear();
  require(list.empty() && std::string_view{released->data} == "first",
          "Clear affected the released list");
}

void check_headers() {
  slist headers;
  require(headers.append("Content-Type: application/json") == CURLE_OK &&
              headers.append("X-Test: borrowed") == CURLE_OK,
          "Header setup failed");
  {
    z::web::curl::easy transfer;
    require(transfer.init() == CURLE_OK &&
                transfer.set_headers(headers) == CURLE_OK,
            "Could not borrow headers");
  }
  require(headers.get() && headers.get()->next &&
              std::string_view{headers.get()->next->data} == "X-Test: borrowed",
          "Handle cleanup invalidated borrowed headers");
}

} // namespace

int main() {
  try {
    const z::web::curl::global environment;
    check_ownership();
    check_headers();
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
