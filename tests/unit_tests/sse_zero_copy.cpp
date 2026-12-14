#include "sse_sample.h"
#include <zpp/web/sse/sse.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {
using namespace z::web::sse;

void require(bool ok, const char *message) {
  if (!ok) {
    throw std::runtime_error(message);
  }
}

struct expected {
  std::string_view payload;
  std::size_t calls{};
};

z::err_t verify(const event_view &ev, void *context) {
  auto &input = *static_cast<expected *>(context);
  require(ev.data.data() == input.payload.data() && ev.data == input.payload,
          "payload is not the original input slice");
  require(ev.type == "message" && ev.id.empty(), "unexpected metadata");
  ++input.calls;
  return z::ERR_OK;
}

void replay(std::string_view body, bool enabled) {
  parser decoder;
  expected input;
  metrics stats;
  decoder.set_event_callback(verify, &input);
  if (enabled) {
    decoder.set_metrics(&stats);
  }
  require(body.size() == 9539, "unexpected body length");
  const auto before = sse_test::allocations();
  for (auto length : sse_test::chunks) {
    const auto chunk = body.substr(0, length);
    require(chunk.starts_with("data: ") && chunk.ends_with("\n\n"),
            "unexpected chunk framing");
    input.payload = chunk.substr(6, length - 8);
    const auto calls = input.calls;
    require(decoder.feed(chunk) == z::ERR_OK && input.calls == calls + 1,
            "expected one callback per chunk");
    body.remove_prefix(length);
  }
  require(body.empty() && input.payload == "[DONE]" && input.calls == 26,
          "unexpected final event");
  require(sse_test::allocations() == before, "heap allocation during replay");
  if (enabled) {
    require(stats.events == 26 && stats.zero_copy_events == 26 &&
                stats.zero_copy_data_events == 26 &&
                stats.payload_bytes == 9331 &&
                stats.zero_copy_payload_bytes == 9331 &&
                stats.copied_payload_bytes == 0 &&
                stats.fragmented_lines == 0 && stats.fragmented_events == 0 &&
                stats.multiline_events == 0 && stats.utf8_repairs == 0,
            "unexpected replay statistics");
  }
}
} // namespace

int main(int argc, char **argv) {
  try {
    std::string body;
    if (argc == 1) {
      body = sse_test::sample();
    } else {
      // An optional local, raw SSE body with the same verified chunk lengths.
      std::ifstream file(argv[1], std::ios::binary);
      require(argc == 2 && file.is_open(), "expected a raw response body");
      body.assign(std::istreambuf_iterator<char>(file), {});
    }
    replay(body, false);
    replay(body, true);
    std::cout << "26 borrowed callbacks, 9331 payload bytes, 0 allocations "
                 "(metrics off and on)\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
