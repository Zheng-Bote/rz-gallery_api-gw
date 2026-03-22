/**
 * SPDX-FileComment: API Gateway for rz-gallery backend ecosystem.
 * SPDX-FileType: SOURCE
 * SPDX-FileContributor: ZHENG Robert
 * SPDX-FileCopyrightText: 2026 ZHENG Robert
 * SPDX-License-Identifier: Apache-2.0
 *
 * @.cursor/rules/file-header.mdc backend/services/gateway/main.cpp
 * @brief Entry point for the rz-gallery Gateway with RBAC and JWT validation.
 * @version 1.2.0
 * @date 2026-03-22
 *
 * @author ZHENG Robert (robert@hase-zheng.net)
 * @copyright Copyright (c) 2026 ZHENG Robert
 *
 * @license Apache-2.0
 */

#include "common/cli.hpp"
#include "common/config.hpp"
#include "common/logging.hpp"

#include <drogon/drogon.h>
#include <jwt-cpp/jwt.h>
#include <pqxx/pqxx>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <print>
#include <format>

namespace {

/**
 * @brief Constructs a PostgreSQL connection string.
 * @param d Database settings.
 * @return std::string Formatted connection string.
 */
std::string dbConnString(const common::ServiceDbSettings& d) {
  return std::format("host={} port={} dbname={} user={} password={} connect_timeout=10", d.db_host,
                     d.db_port, d.db_name, d.db_user, d.db_password);
}

/**
 * @brief Matches an incoming URI path to a backend service name.
 * @param path Request path.
 * @return std::optional<std::string_view> Service identifier or nullopt.
 */
std::optional<std::string_view> matchUpstream(std::string_view path) {
  if (path.starts_with("/api/v1/auth")) return "auth";
  if (path.starts_with("/api/v1/notify")) return "notify";
  if (path.starts_with("/api/v1/logs")) return "log";
  return std::nullopt;
}

/**
 * @brief Returns the base URL for a given upstream service.
 * @param g Gateway settings.
 * @param which Service identifier.
 * @return std::string_view Base URL.
 */
std::string_view baseUrlFor(const common::GatewaySettings& g, std::string_view which) {
  if (which == "auth") return g.auth_base_url;
  if (which == "notify") return g.notify_base_url;
  return g.log_base_url;
}

/**
 * @brief Clones a client request for proxying to an upstream service.
 * @param req Original client request.
 * @return drogon::HttpRequestPtr Cloned request for upstream.
 */
drogon::HttpRequestPtr cloneUpstreamRequest(const drogon::HttpRequestPtr& req) {
  auto out = drogon::HttpRequest::newHttpRequest();
  out->setMethod(req->getMethod());
  std::string pathWithQuery = req->path();
  if (!req->getQuery().empty()) {
    pathWithQuery.push_back('?');
    pathWithQuery += req->getQuery();
  }
  out->setPath(std::move(pathWithQuery));
  out->setPathEncode(false);
  out->setBody(std::string(req->getBody()));
  out->setContentTypeCode(req->getContentType());
  out->setPassThrough(true);
  for (const auto& h : req->getHeaders()) {
    std::string lower = h.first;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower == "host" || lower == "connection") continue;
    out->addHeader(h.first, h.second);
  }
  return out;
}

/**
 * @brief Checks if a user has permission for a specific action on a resource.
 * @param conn Database connection.
 * @param userId User UUID.
 * @param path Request path.
 * @param method HTTP method.
 * @return true if permitted, false otherwise.
 */
bool hasPermission(pqxx::connection& conn, const std::string& userId, std::string_view path, drogon::HttpMethod method) {
    try {
        pqxx::read_transaction rt(conn);
        std::string action = (method == drogon::Get) ? "read" : "write";
        std::string resource;
        if (path.starts_with("/api/v1/notify")) resource = "notify";
        else if (path.starts_with("/api/v1/logs")) resource = "logs";
        else return true;

        std::string permissionName = std::format("{}:{}", resource, action);

        auto r = rt.exec_params(
            "SELECT 1 FROM public.user_roles ur "
            "JOIN public.role_permissions rp ON ur.role_id = rp.role_id "
            "JOIN public.permissions p ON rp.permission_id = p.id "
            "WHERE ur.user_id = $1 AND p.name = $2",
            userId, permissionName);
        
        return !r.empty();
    } catch (...) {
        return false;
    }
}

} // namespace

int main(int argc, char** argv) {
  common::CliOptions cli{};
  if (auto err = common::parseCli(argc, argv, cli)) {
    std::fprintf(stderr, "%s\n", err->c_str());
    return 1;
  }
  const auto cfgPath = common::resolveConfigPath(cli);
  auto loaded = common::loadGatewayOnly(cfgPath);
  if (!loaded) {
    std::fprintf(stderr, "%s\n", loaded.error().c_str());
    return 1;
  }
  const auto settings = std::make_shared<common::GatewaySettings>(*loaded);

  std::print("Gateway starting on {}:{} with {} threads (LogLevel: {})\n", 
             settings->listen_host, settings->listen_port, settings->worker_threads, settings->log_level);
  common::logStartup(settings->log_base_url, "gateway", settings->listen_port, settings->worker_threads, settings->log_level);

  auto conn = std::make_shared<pqxx::connection>(dbConnString(settings->db));

  drogon::app().registerHandler(
      "/health",
      [](const drogon::HttpRequestPtr&,
         std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
        auto r = drogon::HttpResponse::newHttpResponse();
        r->setStatusCode(drogon::k200OK);
        r->setContentTypeCode(drogon::CT_APPLICATION_JSON);
        r->setBody(R"({"service":"gateway","status":"ok"})");
        callback(r);
      },
      {drogon::Get});

  drogon::app().registerPreRoutingAdvice(
      [settings, conn](const drogon::HttpRequestPtr& req,
                 drogon::AdviceCallback&& callback,
                 drogon::AdviceChainCallback&& chain) {
        const std::string& path = req->path();
        const auto which = matchUpstream(path);
        
        if (!which) {
          chain();
          return;
        }

        if (*which != "auth") {
            auto authHeader = req->getHeader("Authorization");
            if (!authHeader.starts_with("Bearer ")) {
                auto resp = drogon::HttpResponse::newHttpResponse();
                resp->setStatusCode(drogon::k401Unauthorized);
                resp->setBody(R"({"error":"missing_token"})");
                callback(resp);
                return;
            }

            std::string token = authHeader.substr(7);
            try {
                auto verifier = jwt::verify()
                    .allow_algorithm(jwt::algorithm::hs256{settings->jwt_secret})
                    .with_issuer("auth_svc");
                auto decoded = jwt::decode(token);
                verifier.verify(decoded);

                std::string userId = decoded.get_payload_claim("user_id").as_string();
                
                if (!hasPermission(*conn, userId, path, req->method())) {
                    auto resp = drogon::HttpResponse::newHttpResponse();
                    resp->setStatusCode(drogon::k403Forbidden);
                    resp->setBody(R"({"error":"forbidden"})");
                    callback(resp);
                    return;
                }
            } catch (...) {
                auto resp = drogon::HttpResponse::newHttpResponse();
                resp->setStatusCode(drogon::k401Unauthorized);
                resp->setBody(R"({"error":"invalid_token"})");
                callback(resp);
                return;
            }
        }

        const std::string base{baseUrlFor(*settings, *which)};
        auto client = drogon::HttpClient::newHttpClient(base);
        auto upstream = cloneUpstreamRequest(req);
        const double timeoutSec = static_cast<double>(settings->proxy_timeout_ms) / 1000.0;
        client->sendRequest(
            upstream,
            [callback = std::move(callback)](drogon::ReqResult res,
                                             const drogon::HttpResponsePtr& resp) {
              if (res != drogon::ReqResult::Ok || !resp) {
                auto err = drogon::HttpResponse::newHttpResponse();
                err->setStatusCode(drogon::k502BadGateway);
                err->setContentTypeCode(drogon::CT_APPLICATION_JSON);
                err->setBody(R"({"error":"upstream_unavailable"})");
                callback(err);
                return;
              }
              callback(resp);
            },
            timeoutSec);
      });

  if (settings->worker_threads > 0) {
    drogon::app().setThreadNum(settings->worker_threads);
  }
  drogon::app().addListener(settings->listen_host, settings->listen_port);
  drogon::app().run();
  common::logShutdown(settings->log_base_url, "gateway", settings->log_level);
  return 0;
}
