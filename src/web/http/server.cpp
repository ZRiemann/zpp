#include <zpp/spdlog.h>
#include <zpp/web/http/server.h>

USE_HTTP

server::server() { spd_trc("[http:server] server()"); }
server::~server() noexcept { spd_trc("[http:server] ~server()"); }
