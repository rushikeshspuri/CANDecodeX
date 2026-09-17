#ifndef CANDECODER_UIHTTPSERVER_H
#define CANDECODER_UIHTTPSERVER_H

/////////////////////////////////////////////////////////////////////
//
//  UiHttpServer.h
//
//  Tiny, dependency-free HTTP server used ONLY by the local web UI
//  (can_decoder_ui). It lets the project build and run without a
//  third-party networking library, which is important because the
//  previously used cpp-httplib header did not compile on every
//  supported toolchain (it needs Windows 10 SDK declarations that
//  older MinGW installations do not provide).
//
//  All operating-system-specific code (WinSock on Windows, POSIX
//  sockets everywhere else) is isolated inside src/UiHttpServer.cpp.
//  This header is pure standard C++11.
//
//  Usage (see src/UiServer.cpp):
//      MiniHttpServer server;
//      server.set_mount_point("/", webDir);
//      server.Get("/health", handler);
//      server.Post("/decode", handler);
//      server.listen("0.0.0.0", 8080);   // blocks until process ends
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <map>
#include <string>

#include <functional>

namespace candecoder {

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       HttpRequest
//  Description :       Parsed HTTP request handed to a registered
//                      handler.
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct HttpRequest
{
    std::string method;                          // "GET", "POST", ...
    std::string path;                            // request path, without query string
    std::map<std::string, std::string> headers;  // lowercase header name -> value
    std::string body;                            // raw request body

    // Uploaded files from a "multipart/form-data" POST body:
    // form field name -> file contents.
    std::map<std::string, std::string> files;

    bool hasFile(const std::string& name) const;
    const std::string& fileContent(const std::string& name) const;
};

/////////////////////////////////////////////////////////////////////
//
//  Struct Name :       HttpResponse
//  Description :       Response filled in by a registered handler.
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

struct HttpResponse
{
    int status;                                  // HTTP status code (200, 400, ...)
    std::string contentType;                     // e.g. "text/html; charset=utf-8"
    std::string body;                            // raw response body
    std::map<std::string, std::string> headers;  // extra response headers

    HttpResponse() : status(200) {}

    void set_content(const std::string& content, const std::string& type);
    void set_header(const std::string& name, const std::string& value);
};

// Server handler: builds `res` from `req`.
typedef std::function<void(const HttpRequest&, HttpResponse&)> HttpHandler;

/////////////////////////////////////////////////////////////////////
//
//  Class Name  :       MiniHttpServer
//  Description :       Minimal local HTTP server: one static mount
//                      point plus registered GET/POST routes.
//  Author :            Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

class MiniHttpServer
{
    public:
        MiniHttpServer();
        ~MiniHttpServer();

        MiniHttpServer(const MiniHttpServer&) = delete;
        MiniHttpServer& operator=(const MiniHttpServer&) = delete;

        // Serve files under `dir` for GET requests whose path starts
        // with `prefix`.
        void set_mount_point(const std::string& prefix, const std::string& dir);

        void Get(const std::string& path, HttpHandler handler);
        void Post(const std::string& path, HttpHandler handler);

        // Bind to `port` and serve HTTP requests. Like httplib's
        // Server::listen(), this call BLOCKS until the process is
        // terminated (Ctrl+C). Returns true once the server is
        // actually listening; on bind failure it prints the reason
        // and returns false.
        bool listen(const std::string& host, int port);

    private:
        void acceptLoop();   // blocking accept + per-connection thread

        struct Impl;   // defined in src/UiHttpServer.cpp with all
                       // OS-specific socket members
        Impl* impl_;
};

} // namespace candecoder

#endif