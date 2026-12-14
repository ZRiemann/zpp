#include "curl_callbacks.h"
#include "tests.h"

#include <curl/curl.h>
#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>
#include <zpp/web/curl/slist.h>
#include <zpp/web/curl/version.h>

#include <zpp/json.hpp>
#include <zpp/spdlog.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

NSB_ZPP
namespace {

std::size_t append_chunk(char *data, std::size_t size, std::size_t count,
                         void *context) noexcept {
  if (size != 1 || context == nullptr) {
    return CURL_WRITEFUNC_ERROR;
  }

  auto &body = *static_cast<std::string *>(context);

  try {
    body.append(data, count);
    spd_trc("[curl:easy] chunk_bytes={} total_bytes={}",
            count, body.size());
  } catch (...) {
    return CURL_WRITEFUNC_ERROR;
  }

  return count;
}
} // namespace

void test_openai_api_http() { spd_inf("todo: test_openai_api_http"); }

void test_openai_api_curl() {
  spd_inf("testing Openai API with curl::easy");
  constexpr char endpoint[] =
      "https://api.deepinfra.com/v1/openai/chat/completions";
  const char *api_key = std::getenv("DEEPINFRA_API_KEY");

  if (api_key == nullptr || *api_key == '\0') {
    spd_err("[curl:easy] DEEPINFRA_API_KEY is not set");
    return;
  }
  const std::string authorization =
      std::string{"Authorization: Bearer "} + api_key;

  const web::curl::global environment;
  environment.version_info();
  std::string response_body;
  curl_test::download_progress progress;
  web::curl::slist headers;
  if (headers.append("Content-Type: application/json") ||
      headers.append(authorization.c_str())) {
    spd_err("[curl:slist] failed to append request headers");
    return;
  }

  constexpr char model[] = "deepseek-ai/DeepSeek-V4.1-Flash-1017";
  //constexpr char reasoning_effort[] = "medium";
  //constexpr char reasoning_effort[] = "low";
  constexpr char reasoning_effort[] = "none";
  //constexpr int max_output_tokens = 16384;
  constexpr int max_output_tokens = 65536;
#pragma region make json body
  z::json request;
  z::json messages(request);
  z::json message(request);
#if 0
  constexpr char prompt[] = R"(你是一名量化交易研究员，请解决以下投资组合优化问题。

初始资金为100万元，有5个候选资产，其年化预期收益率和波动率如下：

A：收益率12%，波动率18%
B：收益率8%，波动率10%
C：收益率15%，波动率25%
D：收益率6%，波动率8%
E：收益率10%，波动率14%

资产相关系数矩阵为：
[
  [1.0, 0.3, 0.6, 0.1, 0.4],
  [0.3, 1.0, 0.2, 0.5, 0.3],
  [0.6, 0.2, 1.0, 0.0, 0.5],
  [0.1, 0.5, 0.0, 1.0, 0.2],
  [0.4, 0.3, 0.5, 0.2, 1.0]
]

约束条件：
1. 禁止做空。
2. 每个资产权重不超过35%。
3. 至少持有3种资产。
4. 权重总和必须为100%。
5. 权重以5%为调整单位。
6. 无风险收益率为2%。

请分别计算以下三种投资组合：
1. 最小波动率组合。
2. 最大夏普比率组合。
3. 年化预期收益率不低于11%的最小波动率组合。

对每种组合进行压力测试，假设所有资产收益率下降30%，波动率上升20%，相关系数保持不变。

请给出计算方法、关键计算结果及约束验证。
如果无法保证全局最优，请明确标注为近似解。

最终回答必须是合法的JSON对象，不要使用Markdown代码块。
JSON至少包含以下字段：

- metadata：计算方法、资产数量、是否精确求解
- assets：原始资产信息数组
- covariance_matrix：协方差矩阵
- portfolios：三个投资组合的对象数组
  - name
  - weights
  - allocations
  - expected_return
  - volatility
  - sharpe_ratio
  - constraints_satisfied
  - violations
  - stress_test
- comparison：组合比较结果
- recommendation：推荐组合及理由
- warnings：警告信息数组
- error：无错误时为null

所有数值使用JSON数字类型，比例使用小数表示，保留6位小数。)";
#else
  constexpr char prompt[] = R"(你好，请简单介绍一下自己。)";
#endif
  if (message.set("role", "user") != ERR_OK ||
      message.set("content", prompt) != ERR_OK) {
    spd_err("[curl:easy] failed to build message");
    return;
  }

  if (messages.push(std::move(message)) != ERR_OK) {
    spd_err("[curl:easy] failed to append message");
    return;
  }

  if (request.set("model", model) != ERR_OK ||
      request.set("messages", std::move(messages)) != ERR_OK ||
      request.set("max_tokens", max_output_tokens) != ERR_OK ||
      request.set("reasoning_effort", reasoning_effort) != ERR_OK ||
      //request.set("stream", false) != ERR_OK) {
      request.set("stream", true) != ERR_OK) { // use SSE
    spd_err("[curl:easy] failed to build request");
    return;
  }

  rapidjson::StringBuffer buffer;
  request.to_string(buffer);

  const std::string_view request_body{buffer.GetString(), buffer.GetSize()};
  spd_inf("[curl:easy] request body_bytes={}", request_body.size());
  spd_inf("[curl:easy] request body={:.256}", request_body);
#pragma endregion

#pragma region configure transfer
  using namespace std::chrono_literals; // for 10s, 500ms
  std::array<char, CURL_ERROR_SIZE> diagnostic{};
  web::curl::easy transfer;

  if (transfer.init() ||
      transfer.set_error_buffer(diagnostic) ||
      transfer.set_connect_timeout(10s) ||
      transfer.set_timeout(600s) ||
      transfer.set_fail_on_http_error(false) ||
      transfer.set_verbose(false) ||
      transfer.set_debug_callback(curl_test::debug_callback) ||
      transfer.set_url(endpoint) ||
      transfer.set_headers(headers) ||
      transfer.set_method(web::http::method::post) ||
      transfer.set_post_body_copy(request_body) ||
      transfer.set_write_callback(append_chunk) ||
      transfer.set_write_data(&response_body) ||
      transfer.set_progress_callback(curl_test::log_download_progress) ||
      transfer.set_progress_data(&progress) ||
      transfer.set_progress_enabled(true)) {
    return;
  }
#pragma endregion

#pragma region perform transfer
  spd_inf("[curl:easy] sending request model={}", model);

  if (transfer.perform() != CURLE_OK) {
    if (diagnostic[0] != '\0') {
      spd_err("[curl:easy] detail={}", diagnostic.data());
    }
    return;
  }
#pragma endregion

#pragma region inspect response
  long status = 0;

  if (transfer.response_code(status) != CURLE_OK) {
    return;
  }

  if (status < 200 || status >= 300) {
    spd_err("[curl:easy] HTTP {} body_bytes={} body={}", status,
            response_body.size(), response_body);
    return;
  }

  spd_inf("[curl:easy] response code={} body_bytes={}", status,
          response_body.size());
  spd_inf("[curl:easy] body={}", response_body);
#pragma endregion
}

void test_openai_api() {
  test_openai_api_curl();
  // test_openai_api_http();
}
NSE_ZPP
