#include <system_error>
#include <zpp/spdlog.h>
#include <zpp/web/http/client.h>

USE_HTTP

client::client() { spd_trc("[http:client] client()"); }
client::~client() noexcept { spd_trc("[http:client] ~client()"); }

std::error_code client::verbose(bool enabled) {
  spd_trc("[http:client] verbose({}):DUMMY", enabled);
  return {};
}

std::error_code client::set_url(std::string_view url) {
  spd_trc("[http:client] set_url({}):DUMMY", url);
  return {};
}

std::error_code client::perform() {
  spd_trc("[http:client] perform():DUMMY");
  return {};
}

std::size_t client::on_write(char *data, std::size_t size, std::size_t count) {
  spd_trc("[http:client] on_write():DUMMY");
  return {};
}
int client::on_progress(std::size_t, std::size_t, std::size_t, std::size_t) {
  spd_trc("[http:client] on_progress():DUMMY");
  return {};
}
