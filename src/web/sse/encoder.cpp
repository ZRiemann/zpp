#include <zpp/web/sse/encoder.h>

#include "utf8.h"

NSB_SSE
namespace {

void append_lines(std::string &record, std::string_view prefix,
                  std::string_view text) {
  for (;;) {
    const auto end = text.find_first_of("\r\n");
    record.append(prefix).append(text.substr(0, end)).push_back('\n');
    if (end == std::string_view::npos) {
      return;
    }
    const bool cr = text[end] == '\r';
    text.remove_prefix(end + 1);
    if (cr && text.starts_with('\n')) {
      text.remove_prefix(1);
    }
  }
}

} // namespace

err_t encoder::encode(const event &ev, std::string &output) {
  if (ev.id.find_first_of("\r\n") != std::string::npos ||
      ev.id.find('\0') != std::string::npos ||
      ev.type.find_first_of("\r\n") != std::string::npos ||
      !detail::invalid_sequence(ev.id).empty() ||
      !detail::invalid_sequence(ev.type).empty() ||
      !detail::invalid_sequence(ev.data).empty()) {
    return ERR_PARAM_INVALID;
  }
  std::string record;
  if (!ev.id.empty()) {
    record.append("id: ").append(ev.id).push_back('\n');
  }
  if (!ev.type.empty() && ev.type != default_event_type) {
    record.append("event: ").append(ev.type).push_back('\n');
  }
  append_lines(record, "data: ", ev.data);
  record.push_back('\n');
  output.append(record);
  return ERR_OK;
}

err_t encoder::comment(std::string_view text, std::string &output) {
  if (!detail::invalid_sequence(text).empty()) {
    return ERR_PARAM_INVALID;
  }
  std::string record;
  append_lines(record, ": ", text);
  record.push_back('\n');
  output.append(record);
  return ERR_OK;
}

err_t encoder::retry(std::chrono::milliseconds interval, std::string &output) {
  if (interval.count() < 0) {
    return ERR_PARAM_INVALID;
  }
  output.append("retry: " + std::to_string(interval.count()) + "\n\n");
  return ERR_OK;
}

void encoder::reset_id(std::string &output) { output.append("id:\n\n"); }

NSE_SSE
