#include <zpp/web/sse/parser.h>

#include "utf8.h"

#include <charconv>

NSB_SSE
namespace {

// Use single-character searches for long lines. Bound lookahead so a batch
// of CR-only lines cannot repeatedly scan the entire remaining input for LF.
std::size_t line_end(std::string_view bytes) noexcept {
  if (bytes.size() < 32) {
    return bytes.find_first_of("\r\n");
  }
  constexpr std::size_t window = 512;
  std::size_t offset = 0;
  while (!bytes.empty()) {
    const auto block = bytes.substr(0, window);
    const auto lf = block.find('\n');
    const auto cr = block.substr(0, lf).find('\r');
    if (cr != std::string_view::npos) {
      return offset + cr;
    }
    if (lf != std::string_view::npos) {
      return offset + lf;
    }
    bytes.remove_prefix(block.size());
    offset += block.size();
  }
  return std::string_view::npos;
}

/// Replace each malformed subsequence with U+FFFD, allocating only on error.
bool decode_line(std::string_view &line, std::string &decoded,
                 std::size_t limit, metrics *stats) {
  auto remaining = line;
  auto invalid = detail::invalid_sequence(remaining);
  if (invalid.empty()) {
    return true;
  }
  constexpr std::string_view replacement = "\xef\xbf\xbd";
  while (!invalid.empty()) {
    const auto valid =
        static_cast<std::size_t>(invalid.data() - remaining.data());
    if (valid > limit - decoded.size() ||
        replacement.size() > limit - decoded.size() - valid) {
      return false;
    }
    decoded.append(remaining.substr(0, valid));
    decoded.append(replacement);
    if (stats) {
      ++stats->utf8_repairs;
    }
    remaining.remove_prefix(valid + invalid.size());
    invalid = detail::invalid_sequence(remaining);
  }
  if (remaining.size() > limit - decoded.size()) {
    return false;
  }
  decoded.append(remaining);
  line = decoded;
  return true;
}

} // namespace

void parser::set_event_callback(event_callback fn, void *context) noexcept {
  callback_ = fn;
  context_ = context;
}

void parser::set_metrics(metrics *stats) noexcept { stats_ = stats; }

// Only views into this call's input may be retained here. An absent view
// selects the corresponding field in storage_, even for an empty value.
struct parser::borrowed_fields {
  std::optional<std::string_view> type;
  std::optional<std::string_view> data;
  std::optional<std::string_view> id;
};

err_t parser::feed(std::string_view bytes) {
  if (error_ != ERR_OK) {
    return error_;
  }
  // A callback or allocation exception leaves this stream unusable.
  error_ = ERR_FAIL;
  // A lone content byte cannot complete a field or require any views.
  if (bytes.size() == 1 && bytes.front() != '\n' && bytes.front() != '\r') {
    skip_lf_ = false;
    if (partial_line_.size() == bounds_.line) {
      return error_ = ERR_OUT_OF_RANGE;
    }
    partial_line_.push_back(bytes.front());
    return error_ = ERR_OK;
  }
  borrowed_fields fields;
  while (!bytes.empty()) {
    if (skip_lf_) {
      skip_lf_ = false;
      if (bytes.front() == '\n') {
        bytes.remove_prefix(1);
        continue;
      }
    }
    const auto end = line_end(bytes);
    auto line = bytes.substr(0, end);
    if (line.size() > bounds_.line - partial_line_.size()) {
      return error_ = ERR_OUT_OF_RANGE;
    }
    if (end == std::string_view::npos) {
      partial_line_.append(line);
      break;
    }
    skip_lf_ = bytes[end] == '\r';
    bytes.remove_prefix(end + 1);
    if (!partial_line_.empty()) {
      partial_line_.append(line);
      line = partial_line_;
      if (stats_) {
        ++stats_->fragmented_lines;
      }
    }
    if (const auto result = consume_line(line, fields); result != ERR_OK) {
      return error_ = result;
    }
    if (!partial_line_.empty()) {
      partial_line_.clear();
    }
  }

  // An event can span feeds even if the last line was complete.
  if (fields.type || has_data_ || has_id_ || !storage_.type.empty()) {
    fragmented_ = true;
    if (fields.type) {
      storage_.type = *fields.type;
      copied_metadata_ |= !fields.type->empty();
    }
    if (fields.id) {
      storage_.id = *fields.id;
      copied_metadata_ |= !fields.id->empty();
    }
    save_data(fields);
  }
  error_ = ERR_OK;
  return ERR_OK;
}

void parser::save_data(borrowed_fields &fields) {
  if (fields.data) {
    storage_.data = *fields.data;
    if (stats_) {
      stats_->copied_payload_bytes += fields.data->size();
    }
    fields.data.reset();
  }
}

err_t parser::consume_line(std::string_view line, borrowed_fields &fields) {
  if (first_line_) {
    first_line_ = false;
    if (line.starts_with("\xef\xbb\xbf")) {
      line.remove_prefix(3);
    }
  }
  if (line.empty()) {
    return dispatch_event(fields);
  }
  const auto raw_size = line.size();
  std::string decoded;
  if (!decode_line(line, decoded, bounds_.line, stats_)) {
    return ERR_OUT_OF_RANGE;
  }
  const auto colon = line.find(':');
  const auto field = line.substr(0, colon);
  auto value = colon == std::string_view::npos ? std::string_view{}
                                               : line.substr(colon + 1);
  if (value.starts_with(' ')) {
    value.remove_prefix(1);
  }

  // Both the assembled line and the repair buffer expire after this call.
  const bool split = !partial_line_.empty();
  const bool borrow = !split && decoded.empty();
  if (field == "data") {
    const auto used = fields.data ? fields.data->size() : storage_.data.size();
    const auto available = bounds_.data - used;
    if (value.size() > available || (has_data_ && value.size() == available)) {
      return ERR_OUT_OF_RANGE;
    }
    fragmented_ |= split;
    if (!has_data_ && borrow) {
      fields.data = value;
    } else {
      if (has_data_) {
        save_data(fields);
        storage_.data.push_back('\n');
        multiline_ = true;
      }
      storage_.data.append(value);
      if (stats_) {
        // A recognized ASCII field prefix is unchanged by UTF-8 repair.
        if (split) {
          stats_->copied_payload_bytes +=
              raw_size - (line.size() - value.size());
        }
        if (!decoded.empty()) {
          stats_->copied_payload_bytes += value.size();
        }
        stats_->copied_payload_bytes += value.size();
      }
    }
    has_data_ = true;
  } else if (field == "event") {
    fragmented_ |= split;
    if (borrow) {
      fields.type = value;
    } else {
      fields.type.reset();
      storage_.type = value;
      copied_metadata_ |= !value.empty();
    }
  } else if (field == "id" && value.find('\0') == std::string_view::npos) {
    if (value.size() > bounds_.id) {
      return ERR_OUT_OF_RANGE;
    }
    fragmented_ |= split;
    if (borrow) {
      fields.id = value;
    } else {
      fields.id.reset();
      storage_.id = value;
      copied_metadata_ |= !value.empty();
    }
    has_id_ = true;
  } else if (field == "retry" && !value.empty() &&
             value.find_first_not_of("0123456789") == std::string_view::npos) {
    std::chrono::milliseconds::rep count{};
    const auto parsed =
        std::from_chars(value.data(), value.data() + value.size(), count);
    if (parsed.ec == std::errc{}) {
      retry_ = std::chrono::milliseconds{count};
    }
  }
  return ERR_OK;
}

err_t parser::dispatch_event(borrowed_fields &fields) {
  // Even an ID-only block commits its ID at the blank line.
  if (has_id_) {
    if (fields.id) {
      last_event_id_ = *fields.id;
      copied_metadata_ |= !fields.id->empty();
    } else {
      last_event_id_.swap(storage_.id);
    }
  }
  err_t result = ERR_OK;
  if (has_data_) {
    event_view ev{fields.type.value_or(storage_.type),
                  fields.data.value_or(storage_.data), last_event_id_};
    if (ev.type.empty()) {
      ev.type = default_event_type;
    }
    if (stats_) {
      ++stats_->events;
      stats_->payload_bytes += ev.data.size();
      stats_->fragmented_events += fragmented_;
      stats_->multiline_events += multiline_;
      if (fields.data) {
        ++stats_->zero_copy_data_events;
        stats_->zero_copy_payload_bytes += ev.data.size();
        if (!copied_metadata_) {
          ++stats_->zero_copy_events;
        }
      }
    }
    if (callback_) {
      result = callback_(ev, context_);
    }
  }
  fields = {};
  clear_event();
  return result;
}

void parser::clear_event() noexcept {
  storage_.type.clear();
  storage_.data.clear();
  storage_.id.clear();
  has_data_ = false;
  has_id_ = false;
  copied_metadata_ = false;
  fragmented_ = false;
  multiline_ = false;
}

void parser::finish() noexcept {
  clear_event();
  partial_line_.clear();
  first_line_ = true;
  skip_lf_ = false;
}

void parser::reset() noexcept {
  finish();
  last_event_id_.clear();
  retry_.reset();
  error_ = ERR_OK;
}

std::string_view parser::last_event_id() const noexcept {
  return last_event_id_;
}

std::optional<std::chrono::milliseconds> parser::retry() const noexcept {
  return retry_;
}

NSE_SSE
