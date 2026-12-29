// REG2_3D_API: the command socket behind PortTestApi. One client at a time, one command at a time: the worker
// thread reads a line, hands it to the frame loop and waits for the answer before reading the next, so a script's
// "teleport, then screenshot" is in the order it wrote it.
#include "testapi.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET ApiSocket;
#define kBadSocket INVALID_SOCKET
#define CloseApiSocket closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int ApiSocket;
#define kBadSocket (-1)
#define CloseApiSocket close
#endif

namespace
{
std::mutex sMutex;
// Never destroyed: a command that comes after `quit` waits on it, and its destructor would wait for that at exit.
std::condition_variable& sSignal = *new std::condition_variable;
std::deque<std::string> sCommands;
std::string sReply;
bool sReplyReady;
bool sCommandOpen;  // a command is being handled and has not answered yet
bool sStarted;
char sShotPath[1024];
char sVkSkyPath[1024];
char sVkWorldPath[1024];
char sGlWorldPath[1024];
char sVkModelsPath[1024];
char sGlModelsPath[1024];
char sVkReflectPath[1024];
char sVkPostPath[1024];
char sGlPostPath[1024];

void Send(ApiSocket client, const std::string& text)
{
    std::string line = text + "\n";
    size_t sent = 0;
    while (sent < line.size())
    {
        const int n = static_cast<int>(send(client, line.c_str() + sent, static_cast<int>(line.size() - sent), 0));
        if (n <= 0)
        {
            return;
        }
        sent += static_cast<size_t>(n);
    }
}

void ServeClient(ApiSocket client)
{
    std::string pending;
    char buffer[1024];
    for (;;)
    {
        const int got = static_cast<int>(recv(client, buffer, sizeof(buffer), 0));
        if (got <= 0)
        {
            return;
        }
        pending.append(buffer, static_cast<size_t>(got));
        size_t newline;
        while ((newline = pending.find('\n')) != std::string::npos)
        {
            std::string command = pending.substr(0, newline);
            pending.erase(0, newline + 1);
            while (!command.empty() && (command.back() == '\r' || command.back() == ' '))
            {
                command.pop_back();
            }
            if (command.empty())
            {
                continue;
            }
            std::string answer;
            {
                std::unique_lock<std::mutex> lock(sMutex);
                sCommands.push_back(command);
                sSignal.wait(lock, [] { return sReplyReady; });
                answer.swap(sReply);
                sReplyReady = false;
            }
            Send(client, answer);
        }
    }
}

void ThreadMain(int port)
{
#if defined(_WIN32)
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
#endif
    const ApiSocket listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == kBadSocket)
    {
        fprintf(stderr, "[testapi] cannot create the socket\n");
        return;
    }
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 || listen(listener, 1) != 0)
    {
        fprintf(stderr, "[testapi] cannot listen on 127.0.0.1:%d\n", port);
        CloseApiSocket(listener);
        return;
    }
    fprintf(stderr, "[testapi] listening on 127.0.0.1:%d\n", port);
    for (;;)
    {
        const ApiSocket client = accept(listener, nullptr, nullptr);
        if (client == kBadSocket)
        {
            continue;
        }
        ServeClient(client);
        CloseApiSocket(client);
    }
}
}  // namespace

namespace PortTestApi
{
bool Start(int port)
{
    if (sStarted || port <= 0)
    {
        return sStarted;
    }
    sStarted = true;
    std::thread(ThreadMain, port).detach();
    return true;
}

void Poll(void (*handler)(const char* pCommand, char* pReply, int replySize))
{
    if (!handler)
    {
        return;
    }
    for (;;)
    {
        std::string command;
        {
            std::lock_guard<std::mutex> lock(sMutex);
            if (sCommandOpen || sCommands.empty())
            {
                return;
            }
            command = sCommands.front();
            sCommands.pop_front();
            sCommandOpen = true;
        }
        char answer[1024];
        answer[0] = 0;
        handler(command.c_str(), answer, static_cast<int>(sizeof(answer)));
        if (answer[0])
        {
            Reply(answer);
        }
        else
        {
            return;  // the handler answers later: a screenshot waits for its frame
        }
    }
}

void Reply(const char* pReply)
{
    {
        std::lock_guard<std::mutex> lock(sMutex);
        sReply = pReply;
        sReplyReady = true;
        sCommandOpen = false;
    }
    sSignal.notify_all();
}

void RequestShot(const char* pPath)
{
    snprintf(sShotPath, sizeof(sShotPath), "%s", pPath ? pPath : "");
}

void TakeShot(char* pPath, int size)
{
    if (sShotPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sShotPath);
        sShotPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void ShotDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok shot %s" : "err shot %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestVkSky(const char* pPath)
{
    snprintf(sVkSkyPath, sizeof(sVkSkyPath), "%s", pPath ? pPath : "");
}

void TakeVkSky(char* pPath, int size)
{
    if (sVkSkyPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sVkSkyPath);
        sVkSkyPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void VkSkyDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok vksky %s" : "err vksky %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestVkWorld(const char* pPath)
{
    snprintf(sVkWorldPath, sizeof(sVkWorldPath), "%s", pPath ? pPath : "");
}

void TakeVkWorld(char* pPath, int size)
{
    if (sVkWorldPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sVkWorldPath);
        sVkWorldPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void VkWorldDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok vkworld %s" : "err vkworld %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestGlWorld(const char* pPath)
{
    snprintf(sGlWorldPath, sizeof(sGlWorldPath), "%s", pPath ? pPath : "");
}

void TakeGlWorld(char* pPath, int size)
{
    if (sGlWorldPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sGlWorldPath);
        sGlWorldPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void GlWorldDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok glworld %s" : "err glworld %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestVkModels(const char* pPath)
{
    snprintf(sVkModelsPath, sizeof(sVkModelsPath), "%s", pPath ? pPath : "");
}

bool VkModelsPending()
{
    return sVkModelsPath[0] != 0;
}

// Turn 306: a GL 3D shot was asked for this frame, so the GL passes have to run even in Vulkan-only mode.
bool GlShotPending()
{
    return sGlWorldPath[0] != 0 || sGlModelsPath[0] != 0 || sGlPostPath[0] != 0;
}

void TakeVkModels(char* pPath, int size)
{
    if (sVkModelsPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sVkModelsPath);
        sVkModelsPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void VkModelsDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok vkmodels %s" : "err vkmodels %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestGlModels(const char* pPath)
{
    snprintf(sGlModelsPath, sizeof(sGlModelsPath), "%s", pPath ? pPath : "");
}

void TakeGlModels(char* pPath, int size)
{
    if (sGlModelsPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sGlModelsPath);
        sGlModelsPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void GlModelsDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok glmodels %s" : "err glmodels %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestVkReflect(const char* pPath)
{
    snprintf(sVkReflectPath, sizeof(sVkReflectPath), "%s", pPath ? pPath : "");
}

bool VkReflectPending()
{
    return sVkReflectPath[0] != 0;
}

void TakeVkReflect(char* pPath, int size)
{
    if (sVkReflectPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sVkReflectPath);
        sVkReflectPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void VkReflectDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok vkreflect %s" : "err vkreflect %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestVkPost(const char* pPath)
{
    snprintf(sVkPostPath, sizeof(sVkPostPath), "%s", pPath ? pPath : "");
}

bool VkPostPending()
{
    return sVkPostPath[0] != 0;
}

void TakeVkPost(char* pPath, int size)
{
    if (sVkPostPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sVkPostPath);
        sVkPostPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void VkPostDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok vkpost %s" : "err vkpost %s", pPath ? pPath : "");
    Reply(answer);
}

void RequestGlPost(const char* pPath)
{
    snprintf(sGlPostPath, sizeof(sGlPostPath), "%s", pPath ? pPath : "");
}

void TakeGlPost(char* pPath, int size)
{
    if (sGlPostPath[0] && pPath && size > 0)
    {
        snprintf(pPath, static_cast<size_t>(size), "%s", sGlPostPath);
        sGlPostPath[0] = 0;
    }
    else if (pPath && size > 0)
    {
        pPath[0] = 0;
    }
}

void GlPostDone(bool ok, const char* pPath)
{
    char answer[1200];
    snprintf(answer, sizeof(answer), ok ? "ok glpost %s" : "err glpost %s", pPath ? pPath : "");
    Reply(answer);
}
}  // namespace PortTestApi
