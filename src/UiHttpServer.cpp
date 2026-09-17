/////////////////////////////////////////////////////////////////////
//
//  UiHttpServer.cpp
//
//  Implementation of the minimal cross-platform HTTP server declared
//  in include/UiHttpServer.h.
//
//  Platform abstraction: Windows uses WinSock2 (linked via ws2_32),
//  every other platform uses POSIX sockets. All OS differences are
//  confined to the small socket-helper block at the top of this
//  file; the request handling code below it is fully portable.
//
//  Only what the web UI needs is implemented:
//    - static file serving from one mount point
//    - GET/POST route handlers
//    - "multipart/form-data" parsing (used for the DBC/ASC upload)
//    - one request per connection (Connection: close), which is the
//      simplest model that works correctly with every browser
//
///////////////////////////////////////////////////////// AUTHOR ////
//
//  Rushikesh Puri
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
//  User-Defined Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include "UiHttpServer.h"

/////////////////////////////////////////////////////////////////////
//
//  System Header Files Inclusion
//
/////////////////////////////////////////////////////////////////////

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

// -----------------------------------------------------------------
// OS-specific socket headers. Keep every platform block limited to
// this section so the rest of the file stays shared source.
// -----------------------------------------------------------------
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace candecoder {

namespace {

/////////////////////////////////////////////////////////////////////
//
//  SOCKET HELPER LAYER
//  Every operating-system difference is confined to these helpers;
//  everything above (in this file) uses only these names.
//
/////////////////////////////////////////////////////////////////////

#ifdef _WIN32
typedef SOCKET SocketHandle;
const SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
typedef int SocketHandle;
const SocketHandle kInvalidSocket = -1;
#endif

void socketCleanup()
{
#ifdef _WIN32
    WSACleanup();
#endif
}

void socketClose(SocketHandle s)
{
    if (s == kInvalidSocket) return;
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
}

std::string socketErrorText()
{
    std::ostringstream ss;
#ifdef _WIN32
    ss << "winsock error " << WSAGetLastError();
#else
    ss << "socket error " << errno;
#endif
    return ss.str();
}

// Read up to `want` bytes. Returns false only on a hard error.
bool socketRead(SocketHandle s, char* buf, size_t want, size_t& gotOut)
{
#ifdef _WIN32
    int n = recv(s, buf, static_cast<int>(want), 0);
#else
    ssize_t n = recv(s, buf, want, 0);
#endif
    if (n < 0) return false;
    gotOut = static_cast<size_t>(n);
    return true;
}

// Write the whole buffer to the socket in bounded chunks (WinSock
// takes an int length, so a >2GB response would otherwise overflow).
bool socketWriteAll(SocketHandle s, const std::string& data)
{
    const size_t kMaxChunk = 64 * 1024;
    size_t sent = 0;
    while (sent < data.size())
    {
        size_t want = data.size() - sent;
        if (want > kMaxChunk) want = kMaxChunk;
#ifdef _WIN32
        int n = send(s, data.data() + sent, static_cast<int>(want), 0);
#else
        ssize_t n = send(s, data.data() + sent, want, 0);
#endif
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

// -----------------------------------------------------------------
// Small string utilities (no external dependencies).
// -----------------------------------------------------------------

std::string trim(const std::string& s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

void toLower(std::string& s)
{
    for (size_t i = 0; i < s.size(); ++i)
    {
        s[i] = static_cast<char>(
            std::tolower(static_cast<unsigned char>(s[i])));
    }
}

// -----------------------------------------------------------------
// Static file helpers.
// -----------------------------------------------------------------

std::string readFileBytes(const std::string& path)
{
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string extensionOf(const std::string& path)
{
    size_t dot = path.find_last_of('.');
    size_t slash = path.find_last_of('/');
    if (dot == std::string::npos) return "";
    if (slash != std::string::npos && dot < slash) return "";
    return path.substr(dot + 1);
}

std::string mimeTypeOf(const std::string& path)
{
    std::string ext = extensionOf(path);
    toLower(ext);
    if (ext == "html") return "text/html; charset=utf-8";
    if (ext == "css")  return "text/css; charset=utf-8";
    if (ext == "js")   return "application/javascript; charset=utf-8";
    if (ext == "json") return "application/json";
    if (ext == "txt")  return "text/plain; charset=utf-8";
    if (ext == "svg")  return "image/svg+xml";
    if (ext == "png")  return "image/png";
    if (ext == "ico")  return "image/x-icon";
    return "application/octet-stream";
}

// URL-decode a request path (replaces %XX sequences).
std::string urlDecode(const std::string& s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size())
        {
            int hi = std::isdigit(static_cast<unsigned char>(s[i + 1]))
                         ? s[i + 1] - '0'
                         : (std::tolower(static_cast<unsigned char>(s[i + 1])) - 'a' + 10);
            int lo = std::isdigit(static_cast<unsigned char>(s[i + 2]))
                         ? s[i + 2] - '0'
                         : (std::tolower(static_cast<unsigned char>(s[i + 2])) - 'a' + 10);
            if (hi >= 0 && hi < 16 && lo >= 0 && lo < 16)
            {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

// -----------------------------------------------------------------
// multipart/form-data parser. The browser sends the DBC + ASC files
// this way. Only the file "name=..." fields are extracted.
// -----------------------------------------------------------------

std::string boundaryOf(const std::string& contentType)
{
    size_t pos = contentType.find("boundary=");
    if (pos == std::string::npos) return "";
    std::string b = contentType.substr(pos + 9);
    if (!b.empty() && b[0] == '"')
    {
        size_t end = b.find('"', 1);
        b = (end == std::string::npos) ? b.substr(1) : b.substr(1, end - 1);
    }
    return b;
}

void parseMultipart(const std::string& body, const std::string& boundary,
                    std::map<std::string, std::string>& filesOut)
{
    if (boundary.empty()) return;

    const std::string marker = "--" + boundary;
    size_t pos = 0;
    while (pos < body.size())
    {
        size_t partStart = body.find(marker, pos);
        if (partStart == std::string::npos) break;

        // A part runs from the end of one boundary marker to the start
        // of the next one. The closing marker "---boundary--" only has
        // a "--" suffix after it, so it naturally terminates the final
        // part (partEnd is not found from there).
        size_t partEnd = body.find(marker, partStart + marker.size());
        size_t contentStart = partStart + marker.size();
        size_t contentEnd;
        if (partEnd == std::string::npos)
        {
            contentEnd = body.size();
            pos = body.size();
        }
        else
        {
            contentEnd = partEnd;
            pos = partEnd;      // the next part starts at this boundary
        }

        std::string part = body.substr(contentStart, contentEnd - contentStart);
        // Strip the single CRLF that delimits the part from its
        // boundaries; any other line endings belong to the file data.
        if (part.size() >= 2 && part.compare(0, 2, "\r\n") == 0)
            part.erase(0, 2);
        if (part.size() >= 2 && part.compare(part.size() - 2, 2, "\r\n") == 0)
            part.erase(part.size() - 2);

        size_t headerEnd = part.find("\r\n\r\n");
        if (headerEnd == std::string::npos)
        {
            continue;
        }

        std::string partHeaders = part.substr(0, headerEnd);
        std::string content = part.substr(headerEnd + 4);

        // Extract field name from:
        //   Content-Disposition: form-data; name="dbc"; ...
        std::string fieldName;
        size_t np = partHeaders.find("name=\"");
        if (np != std::string::npos)
        {
            size_t start = np + 6;
            size_t end = partHeaders.find('"', start);
            if (end != std::string::npos)
                fieldName = partHeaders.substr(start, end - start);
        }
        if (!fieldName.empty()) filesOut[fieldName] = content;
    }
}

} // namespace

/////////////////////////////////////////////////////////////////////
//
//  HttpRequest implementation
//
/////////////////////////////////////////////////////////////////////

bool HttpRequest::hasFile(const std::string& name) const
{
    return files.find(name) != files.end();
}

const std::string& HttpRequest::fileContent(const std::string& name) const
{
    static const std::string empty;
    std::map<std::string, std::string>::const_iterator it = files.find(name);
    if (it == files.end()) return empty;
    return it->second;
}

/////////////////////////////////////////////////////////////////////
//
//  HttpResponse implementation
//
/////////////////////////////////////////////////////////////////////

void HttpResponse::set_content(const std::string& content, const std::string& type)
{
    body = content;
    contentType = type;
}

void HttpResponse::set_header(const std::string& name, const std::string& value)
{
    headers[name] = value;
}

/////////////////////////////////////////////////////////////////////
//
//  MiniHttpServer private implementation. Holds the OS-specific
//  socket handle plus the routing and mount state.
//
/////////////////////////////////////////////////////////////////////

struct MiniHttpServer::Impl
{
    SocketHandle listenSock;
    std::string mountDir;                          // served under "/"
    std::map<std::string, HttpHandler> getRoutes;
    std::map<std::string, HttpHandler> postRoutes;

    Impl() : listenSock(kInvalidSocket) {}

    void handleConnection(SocketHandle sock);
    void handleRequest(const HttpRequest& req, HttpResponse& res);
    bool serveStatic(const std::string& path, HttpResponse& res);
    void sendResponse(SocketHandle sock, const HttpResponse& res);
};

MiniHttpServer::MiniHttpServer() : impl_(new Impl())
{
#ifdef _WIN32
    // WinSock must be initialised before any socket call. It is safe
    // to call on every construction; WinSock reference-counts it.
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
    {
        std::cerr << "[UiServer] WSAStartup() failed\n";
    }
#endif
}

MiniHttpServer::~MiniHttpServer()
{
    socketClose(impl_->listenSock);
    socketCleanup();
    delete impl_;
}

void MiniHttpServer::set_mount_point(const std::string& /*prefix*/,
                                     const std::string& dir)
{
    // The UI only needs a single "/" mount point: every static GET is
    // looked up under mountDir, so the prefix itself is not stored.
    impl_->mountDir = dir;
}

void MiniHttpServer::Get(const std::string& path, HttpHandler handler)
{
    impl_->getRoutes[path] = handler;
}

void MiniHttpServer::Post(const std::string& path, HttpHandler handler)
{
    impl_->postRoutes[path] = handler;
}

bool MiniHttpServer::listen(const std::string& /*host*/, int port)
{
    SocketHandle s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSocket)
    {
        std::cerr << "[UiServer] socket() failed: " << socketErrorText() << "\n";
        return false;
    }

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&yes), sizeof(yes));

    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    addr.sin_addr.s_addr = htonl(INADDR_ANY);   // "0.0.0.0"

    if (bind(s, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0)
    {
        std::cerr << "[UiServer] bind() failed: " << socketErrorText()
                  << " (is port " << port << " already in use?)\n";
        socketClose(s);
        return false;
    }
    if (::listen(s, 16) != 0)
    {
        std::cerr << "[UiServer] listen() failed: " << socketErrorText() << "\n";
        socketClose(s);
        return false;
    }

    impl_->listenSock = s;
    std::cout << "[UiServer] serving (Ctrl+C to stop)...\n";
    acceptLoop();
    return true;
}

void MiniHttpServer::acceptLoop()
{
    for (;;)
    {
        struct sockaddr_in client;
#ifdef _WIN32
        int clientLen = static_cast<int>(sizeof(client));
        SocketHandle sock = accept(impl_->listenSock,
                                   reinterpret_cast<struct sockaddr*>(&client),
                                   &clientLen);
#else
        socklen_t clientLen = sizeof(client);
        SocketHandle sock = accept(impl_->listenSock,
                                   reinterpret_cast<struct sockaddr*>(&client),
                                   &clientLen);
#endif
        if (sock == kInvalidSocket)
        {
            std::cerr << "[UiServer] accept() failed: " << socketErrorText() << "\n";
            continue;
        }
        // Each connection runs on its own thread so the accept loop
        // never blocks behind a slow request.
        std::thread t(&MiniHttpServer::Impl::handleConnection, impl_, sock);
        t.detach();
    }
}

void MiniHttpServer::Impl::handleRequest(const HttpRequest& req, HttpResponse& res)
{
    const std::map<std::string, HttpHandler>* table = 0;
    if (req.method == "POST") table = &postRoutes;
    else if (req.method == "GET") table = &getRoutes;

    if (table != 0)
    {
        std::map<std::string, HttpHandler>::const_iterator it = table->find(req.path);
        if (it != table->end())
        {
            (it->second)(req, res);
            return;
        }
    }

    if (req.method == "GET" && serveStatic(req.path, res)) return;

    res.status = 404;
    res.set_content("404 Not Found\n", "text/plain; charset=utf-8");
}

bool MiniHttpServer::Impl::serveStatic(const std::string& rawPath, HttpResponse& res)
{
    if (mountDir.empty()) return false;

    std::string path = urlDecode(rawPath);

    // Only flat files inside the mount directory are served. Path
    // traversal ("..") and absolute paths are rejected.
    if (path.find("..") != std::string::npos) return false;
    if (!path.empty() && path[0] != '/') return false;

    std::string rel = (path == "/") ? "index.html" : path.substr(1);
    std::string full = mountDir + "/" + rel;

    std::string content = readFileBytes(full);
    if (content.empty()) return false;

    res.status = 200;
    res.contentType = mimeTypeOf(full);
    res.body = content;
    return true;
}

void MiniHttpServer::Impl::sendResponse(SocketHandle sock, const HttpResponse& res)
{
    std::ostringstream out;
    out << "HTTP/1.1 " << res.status << " "
        << ((res.status == 200) ? "OK" : (res.status == 400 ? "Bad Request"
             : (res.status == 404 ? "Not Found" : "Error"))) << "\r\n"
        << "Content-Type: "
        << (res.contentType.empty() ? "application/octet-stream" : res.contentType)
        << "\r\n"
        << "Content-Length: " << res.body.size() << "\r\n"
        << "Connection: close\r\n";

    for (std::map<std::string, std::string>::const_iterator it = res.headers.begin();
         it != res.headers.end(); ++it)
    {
        out << it->first << ": " << it->second << "\r\n";
    }

    out << "\r\n" << res.body;

    if (!socketWriteAll(sock, out.str()))
    {
        std::cerr << "[UiServer] failed to send response: "
                  << socketErrorText() << "\n";
    }
}

void MiniHttpServer::Impl::handleConnection(SocketHandle sock)
{
    std::string raw;
    std::string head;
    std::string body;
    size_t headerEnd = std::string::npos;

    // 1. Read until the end of the header block.
    while (headerEnd == std::string::npos)
    {
        char buf[4096];
        size_t got = 0;
        if (!socketRead(sock, buf, sizeof(buf), got) || got == 0) break;
        raw.append(buf, got);
        if (raw.size() > 64 * 1024) break;   // unreasonable header
        headerEnd = raw.find("\r\n\r\n");
    }

    if (headerEnd == std::string::npos)
    {
        socketClose(sock);
        return;
    }

    head = raw.substr(0, headerEnd);
    body = raw.substr(headerEnd + 4);

    // 2. Parse the request line and headers.
    HttpRequest req;
    {
        std::istringstream iss(head);
        std::string line;
        if (std::getline(iss, line))
        {
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            std::istringstream reqLine(line);
            std::string httpVersion;
            if (!(reqLine >> req.method >> req.path >> httpVersion))
            {
                socketClose(sock);
                return;
            }
        }
        while (std::getline(iss, line))
        {
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (line.empty()) break;
            size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string name = trim(line.substr(0, colon));
            toLower(name);
            std::string value = trim(line.substr(colon + 1));
            req.headers[name] = value;
        }
    }

    // 3. Read the rest of the body per Content-Length.
    {
        std::map<std::string, std::string>::const_iterator it =
            req.headers.find("content-length");
        size_t contentLength = 0;
        if (it != req.headers.end())
            contentLength = std::strtoull(it->second.c_str(), NULL, 10);
        while (body.size() < contentLength)
        {
            char buf[4096];
            size_t got = 0;
            if (!socketRead(sock, buf, sizeof(buf), got) || got == 0) break;
            body.append(buf, got);
        }
    }

    // 4. Split the query string off the path.
    {
        size_t q = req.path.find('?');
        if (q != std::string::npos) req.path = req.path.substr(0, q);
    }

    // 5. Parse multipart form data (the DBC + ASC upload).
    {
        std::map<std::string, std::string>::const_iterator it =
            req.headers.find("content-type");
        if (it != req.headers.end() &&
            it->second.find("multipart/form-data") != std::string::npos)
        {
            parseMultipart(body, boundaryOf(it->second), req.files);
        }
    }

    // 6. Route the request and send the response.
    HttpResponse res;
    handleRequest(req, res);
    sendResponse(sock, res);

    socketClose(sock);
}

} // namespace candecoder