#include <zpp/web/sse/sse.h>

#include <chrono>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace std::chrono_literals;
using namespace std::string_view_literals;
using namespace z::web::sse;

void require(bool ok, const char *message) {
  if (!ok) {
    throw std::runtime_error(message);
  }
}

z::err_t collect(const event_view &ev, void *context) {
  static_cast<std::vector<event> *>(context)->push_back(
      {std::string(ev.type), std::string(ev.data), std::string(ev.id)});
  return z::ERR_OK;
}

void check_fragments() {
  constexpr auto stream = "\xef\xbb\xbf: heartbeat\r\nretry: 00500\rid: 12\r\r"
                          "event: quote\r\ndata:  上海\ndata: a:b\r\n\r\n"
                          "id: bad\0id\nunknown: 3\nData: ignored\ndata\n\n"
                          "retry: -5\nretry: 9999999999999999999999\nid\n\n"
                          "data: [DONE]\n\nid: lost\ndata: incomplete\n"sv;
  for (std::size_t step = 1; step <= stream.size(); ++step) {
    parser decoder;
    std::vector<event> events;
    decoder.set_event_callback(collect, &events);
    for (std::size_t i = 0; i < stream.size(); i += step) {
      require(decoder.feed(stream.substr(i, step)) == z::ERR_OK, "feed");
    }
    decoder.finish();
    require(events.size() == 3, "dispatch count");
    require(events[0].type == "quote" && events[0].id == "12" &&
                events[0].data == " 上海\na:b",
            "multiline or inherited ID");
    require(events[1].type == "message" && events[1].data.empty() &&
                events[1].id == "12",
            "empty data or NUL ID");
    require(events[2].id.empty() && events[2].data == "[DONE]",
            "ID clear or sentinel");
    require(decoder.retry() == 500ms && decoder.last_event_id().empty(),
            "stream state");
  }
}

void check_split_points() {
  constexpr auto stream = "\xef\xbb\xbf"
                          "event: Long-lived preceding type\r\n"
                          "id: 1234567890123456789012345\r\n"
                          "data: 一行比较长的 UTF-8 文本\r\ndata: two\n\r"
                          "data: \xff!\n\n"sv;
  for (std::size_t i = 0; i <= stream.size(); ++i) {
    parser decoder;
    std::vector<event> events;
    decoder.set_event_callback(collect, &events);
    {
      std::string first(stream.substr(0, i));
      require(decoder.feed(first) == z::ERR_OK, "split prefix");
      first.assign(first.size(), '?');
    }
    require(decoder.feed(stream.substr(i)) == z::ERR_OK, "split suffix");
    require(
        events.size() == 2 && events[0].type == "Long-lived preceding type" &&
            events[0].id == "1234567890123456789012345" &&
            events[0].data == "一行比较长的 UTF-8 文本\ntwo" &&
            events[1].id == events[0].id && events[1].data == "\xef\xbf\xbd!",
        "expired prefix or decoded view");
  }
}

struct slices {
  std::string_view type;
  std::string_view data;
  std::string_view id;
  bool borrow_type;
  bool borrow_data;
};

z::err_t check_slice(const event_view &ev, void *ctx) {
  auto &next = *static_cast<std::span<const slices> *>(ctx);
  require(!next.empty(), "unexpected callback");
  const auto &expected = next.front();
  next = next.subspan(1);
  require(ev.data == expected.data && ev.type == expected.type &&
              ev.id == expected.id,
          "mixed event contents");
  if (expected.borrow_type) {
    require(ev.type.data() == expected.type.data(), "type was copied");
  }
  if (expected.borrow_data) {
    require(ev.data.data() == expected.data.data(), "payload was copied");
  }
  return z::ERR_OK;
}

void check_borrowing() {
  constexpr auto first = "event: quote\ndata: abc\n\ndata: a\ndata: b\n\n"
                         "data: xyz\n\nevent: delta\nid: 7\n"sv;
  constexpr auto second = "data: payload\n\ndata: end\n\n"sv;
  const slices cases[]{
      {first.substr(7, 5), first.substr(19, 3), "", true, true},
      {"message", "a\nb", "", false, false},
      {"message", first.substr(first.find("xyz"), 3), "", false, true},
      {"delta", second.substr(6, 7), "7", false, true},
      {"message", second.substr(second.find("end"), 3), "7", false, true},
  };
  std::span<const slices> next = cases;
  parser decoder;
  metrics stats;
  decoder.set_metrics(&stats);
  decoder.set_event_callback(check_slice, &next);
  require(decoder.feed(first) == z::ERR_OK &&
              decoder.feed(second) == z::ERR_OK && next.empty(),
          "mixed event dispatch");
  require(stats.events == 5 && stats.zero_copy_events == 3 &&
              stats.zero_copy_data_events == 4 && stats.payload_bytes == 19 &&
              stats.zero_copy_payload_bytes == 16 &&
              stats.copied_payload_bytes == 2 && stats.multiline_events == 1 &&
              stats.fragmented_events == 1,
          "mixed ownership statistics");
}

void check_line_boundaries() {
  for (auto offset : {31, 32, 511, 512, 513, 1024}) {
    const std::string data(offset - 6, 'x');
    const auto input = "data: " + data + "\r\rdata: two\r\n\r\ndata: three\n\n";
    std::vector<event> events;
    parser decoder;
    decoder.set_event_callback(collect, &events);
    require(decoder.feed(input) == z::ERR_OK && events.size() == 3 &&
                events[0].data == data && events[1].data == "two" &&
                events[2].data == "three",
            "mixed line endings at search window boundary");
  }
  parser decoder;
  metrics stats;
  decoder.set_metrics(&stats);
  std::vector<event> events;
  decoder.set_event_callback(collect, &events);
  require(decoder.feed("id: old\nevent: old\neve") == z::ERR_OK &&
              decoder.feed("nt: split\nid: new\nevent: final\ndata: x\n\n") ==
                  z::ERR_OK &&
              events.size() == 1 && events[0].type == "final" &&
              events[0].id == "new" && stats.zero_copy_data_events == 1 &&
              stats.zero_copy_events == 0,
          "borrowed metadata overrides staged fields");
  require(decoder.feed("event: old\nevent: bad\xff\nid: a\nid: b\xff\n"
                       "data: y\n\n") == z::ERR_OK &&
              events.size() == 2 && events[1].type == "bad\xef\xbf\xbd" &&
              events[1].id == "b\xef\xbf\xbd" && stats.utf8_repairs == 2 &&
              stats.zero_copy_data_events == 2,
          "repaired metadata overrides borrowed fields");
}

void check_metrics() {
  parser decoder;
  metrics a, b;
  decoder.set_metrics(&a);
  for (int i = 0; i < 99; ++i) {
    require(decoder.feed("data: abc\n\n") == z::ERR_OK, "whole event");
  }
  require(decoder.feed("data: a") == z::ERR_OK &&
              decoder.feed("b") == z::ERR_OK &&
              decoder.feed("c\n\n") == z::ERR_OK,
          "fragmented event");
  require(a.events == 100 && a.zero_copy_events == 99 &&
              a.zero_copy_data_events == 99 && a.payload_bytes == 300 &&
              a.zero_copy_payload_bytes == 297 && a.copied_payload_bytes == 6 &&
              a.fragmented_lines == 1 && a.fragmented_events == 1,
          "99 percent borrowing");
  decoder.set_metrics(&b);
  decoder.finish();
  decoder.reset();
  require(decoder.feed("id: a\n\n: ignored\n\ndata: a\ndata: b\n") ==
                  z::ERR_OK &&
              decoder.feed("\ndata: \xff!\n\n") == z::ERR_OK,
          "metrics across reset");
  require(a.events == 100 && b.events == 2 && b.multiline_events == 1 &&
              b.fragmented_events == 1 && b.utf8_repairs == 1 &&
              b.payload_bytes == 7 && b.copied_payload_bytes == 10,
          "repair and multiline metrics");
  decoder.set_metrics(nullptr);
  require(decoder.feed("data\n\n") == z::ERR_OK && b.events == 2,
          "detached metrics");
  b.reset();
  decoder.set_metrics(&b);
  require(decoder.feed("id: 1\ndata\n\ndata:\n\n") == z::ERR_OK &&
              b.events == 2 && b.zero_copy_events == 1 &&
              b.zero_copy_data_events == 2 && b.payload_bytes == 0 &&
              b.copied_payload_bytes == 0 && b.utf8_repairs == 0,
          "empty data and persistent ID");
  decoder.set_event_callback(
      [](const event_view &, void *) { return z::ERR_END; }, nullptr);
  require(decoder.feed("data: a\n\ndata: b\n\n") == z::ERR_END &&
              b.events == 3 && b.payload_bytes == 1,
          "count before cancellation");
}

void check_lifecycle() {
  parser decoder;
  std::vector<event> events;
  decoder.set_event_callback(collect, &events);
  require(decoder.feed("id: x\n\nretry: 0\nid: y\ndata: partial") == z::ERR_OK,
          "partial");
  decoder.finish();
  require(decoder.last_event_id() == "x" && decoder.retry() == 0ms,
          "unfinished ID");
  require(decoder.feed("\xef\xbb\xbf"
                       "data: \xe2\x82!\r\r") == z::ERR_OK &&
              events.size() == 1 && events.front().data == "\xef\xbf\xbd!" &&
              events.front().id == "x",
          "UTF-8 recovery");
  decoder.reset();
  require(!decoder.retry() && decoder.last_event_id().empty(), "reset");
  int calls = 0;
  decoder.set_event_callback(
      [](const event_view &, void *ctx) {
        ++*static_cast<int *>(ctx);
        return z::ERR_END;
      },
      &calls);
  require(decoder.feed("data: 1\n\ndata: 2\n\n") == z::ERR_END &&
              decoder.feed("data: 3\n\n") == z::ERR_END && calls == 1,
          "callback cancellation");
  decoder.reset();
  decoder.set_event_callback(
      [](const event_view &, void *) -> z::err_t {
        throw std::runtime_error("handler failure");
      },
      nullptr);
  bool threw = false;
  try {
    const auto result = decoder.feed("data: throw\n\n");
    (void)result;
  } catch (const std::runtime_error &) {
    threw = true;
  }
  require(threw && decoder.feed({}) == z::ERR_FAIL, "exception state");
  decoder.reset();
  decoder.set_event_callback(nullptr, nullptr);
  require(decoder.feed("id: reset\ndata: test\n\n") == z::ERR_OK &&
              decoder.last_event_id() == "reset",
          "callback detach");
}

void check_limits() {
  parser decoder({8, 3, 1});
  require(decoder.feed("data: a\ndata: b\n\n") == z::ERR_OK,
          "exact data limit");
  require(decoder.feed("data:abc\ndata:\n") == z::ERR_OUT_OF_RANGE,
          "multiline overflow");
  decoder.reset();
  require(decoder.feed("12345678") == z::ERR_OK &&
              decoder.feed("9") == z::ERR_OUT_OF_RANGE,
          "partial line overflow");
  decoder.reset();
  require(decoder.feed("id:xx\n") == z::ERR_OUT_OF_RANGE, "ID overflow");
  decoder.reset();
  require(decoder.feed("data: \xff\n") == z::ERR_OUT_OF_RANGE,
          "replacement overflow");
}

void check_encoder() {
  std::string wire;
  require(encoder::comment("hi\r\ndata: ignored", wire) == z::ERR_OK &&
              encoder::retry(25ms, wire) == z::ERR_OK &&
              encoder::encode({"price", " a\r\nb\rc\n", "7"}, wire) ==
                  z::ERR_OK,
          "encode");
  encoder::reset_id(wire);
  require(encoder::encode({}, wire) == z::ERR_OK &&
              wire ==
                  ": hi\n: data: ignored\n\nretry: 25\n\nid: 7\nevent: price\n"
                  "data:  a\ndata: b\ndata: c\ndata: \n\nid:\n\ndata: \n\n",
          "wire format");
  const auto expected = wire;
  require(encoder::retry(-1ms, wire) == z::ERR_PARAM_INVALID &&
              encoder::encode({"x\ny", "", ""}, wire) == z::ERR_PARAM_INVALID &&
              encoder::encode({"", "", std::string(1, '\0')}, wire) ==
                  z::ERR_PARAM_INVALID &&
              encoder::comment("\xf4\x90\x80\x80", wire) ==
                  z::ERR_PARAM_INVALID &&
              wire == expected,
          "invalid input modified output");
  parser decoder;
  std::vector<event> events;
  decoder.set_event_callback(collect, &events);
  require(decoder.feed(wire) == z::ERR_OK && events.size() == 2 &&
              events[0].type == "price" && events[0].data == " a\nb\nc\n" &&
              events[0].id == "7" && events[1].id.empty() &&
              events[1].data.empty() && decoder.retry() == 25ms,
          "round trip");
}
} // namespace

int main() {
  try {
    check_fragments();
    check_split_points();
    check_borrowing();
    check_line_boundaries();
    check_metrics();
    check_lifecycle();
    check_limits();
    check_encoder();
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
