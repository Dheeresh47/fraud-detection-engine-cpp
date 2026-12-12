// HTTP layer: routing, request checks and error replies. No business logic lives here.
#include "service.h"
#include <charconv>
#include <httplib.h>
#include <iostream>

using fraud::ApiError;
using fraud::Json;

namespace
{
void reply(httplib::Response &response, int status, const Json &body)
{
    response.status = status;
    response.set_content(body.dump(-1, ' ', false, Json::error_handler_t::replace), "application/json");
}

template <typename Number> Number number(const std::string &text)
{
    Number value{};
    const char *end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc() || stop != end)
        throw ApiError(400, "Expected a number, got '" + text + "'");
    return value;
}

// The API has no login, so it only answers requests addressed to this machine. Checking the Host
// header stops a web page from reaching it through DNS rebinding, and requiring a JSON content type
// on writes stops cross-site form posts.
void checkRequest(const httplib::Request &request)
{
    const std::string host = request.get_header_value("Host");
    const std::string port = ":" + std::to_string(request.local_port);
    if (host != "127.0.0.1" + port && host != "localhost" + port && host != "localhost:5173" &&
        host != "127.0.0.1:5173")
        throw ApiError(403, "Only local requests are accepted");
    if (request.method == "POST" && request.get_header_value("Content-Type").rfind("application/json", 0) != 0)
        throw ApiError(415, "Content-Type must be application/json");
}

// Runs a handler and turns anything it throws into a JSON error.
template <typename Handler> httplib::Server::Handler guarded(int successStatus, Handler handler)
{
    return [successStatus, handler](const httplib::Request &request, httplib::Response &response) {
        try
        {
            checkRequest(request);
            response.set_header("X-Content-Type-Options", "nosniff");
            reply(response, successStatus, handler(request));
        }
        catch (const ApiError &e)
        {
            reply(response, e.status, {{"error", e.what()}});
        }
        catch (const std::exception &e)
        {
            std::cerr << request.method << " " << request.path << ": " << e.what() << "\n";
            reply(response, 500, {{"error", "Internal error"}});
        }
    };
}

Json jsonBody(const httplib::Request &request)
{
    const Json body = Json::parse(request.body, nullptr, false);
    if (body.is_discarded())
        throw ApiError(400, "Body is not valid JSON");
    return body;
}

void addRoutes(httplib::Server &server, fraud::Service &service)
{
    server.Get("/api/health", guarded(200, [](const auto &) { return Json{{"ok", true}}; }));
    server.Get("/api/stats", guarded(200, [&](const auto &) { return service.stats(); }));
    server.Get("/api/cases", guarded(200, [&](const auto &) { return service.cases(); }));
    server.Get("/api/graph", guarded(200, [&](const auto &) { return service.graph(); }));
    server.Get("/api/rules", guarded(200, [&](const auto &) { return service.rulesList(); }));
    server.Get("/api/model", guarded(200, [&](const auto &) { return service.model(); }));
    server.Get("/api/transactions", guarded(200, [&](const httplib::Request &r) {
        const int limit = r.has_param("limit") ? number<int>(r.get_param_value("limit")) : 50;
        return service.transactions(r.get_param_value("decision"), limit);
    }));
    server.Get(R"(/api/transactions/(\d+))", guarded(200, [&](const httplib::Request &r) {
        return service.transaction(number<long long>(r.matches[1].str()));
    }));
    server.Post("/api/transactions",
                guarded(201, [&](const httplib::Request &r) { return service.score(jsonBody(r)); }));
    server.Post(R"(/api/transactions/(\d+)/review)", guarded(201, [&](const httplib::Request &r) {
        return service.review(number<long long>(r.matches[1].str()), jsonBody(r));
    }));
    server.Post("/api/simulate",
                guarded(201, [&](const httplib::Request &r) { return service.simulate(jsonBody(r)); }));
    server.Post("/api/reset", guarded(200, [&](const auto &) { return service.reset(); }));
}
} // namespace

int main(int argc, char **argv)
{
    std::string database = "fraud.db", web = "web/dist", metrics = "ml/metrics.json";
    try
    {
        int port = 8080;
        for (int i = 1; i + 1 < argc; i += 2)
        {
            const std::string flag = argv[i], value = argv[i + 1];
            if (flag == "--port")
                port = number<int>(value);
            else if (flag == "--db")
                database = value;
            else if (flag == "--web")
                web = value;
            else if (flag == "--metrics")
                metrics = value;
            else
                throw std::runtime_error("Unknown option " + flag);
        }

        fraud::Service service(database, metrics);
        httplib::Server server;
        server.set_payload_max_length(16 * 1024);

        addRoutes(server, service);
        server.set_mount_point("/", web); // the built dashboard, when it exists

        // Bound to the loopback address only.
        if (!server.bind_to_port("127.0.0.1", port))
            throw std::runtime_error("Port " + std::to_string(port) + " is not available");
        std::cout << "Fraud console running on http://localhost:" << port << std::endl;
        server.listen_after_bind();
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
