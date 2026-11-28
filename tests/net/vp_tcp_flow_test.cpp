#include "win32_compat.h"
#include "vdmplay.h"
#include "vp_sock_posix.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" int vpPumpNet(int timeoutMs);

// Allow the engine's initial timer pass, then hold its clock still. The
// producer must resume through FD_WRITE instead of the 250 ms timer.
#undef GetTickCount
extern "C" DWORD GetTickCount() { return 1000; }

static void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static bool TakeFlowMessage(UINT wanted)
{
    bool found = false;
    MSG message{};
    while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE))
        found |= message.message == wanted;
    return found;
}

int main()
{
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    Require(listener >= 0, "cannot open loopback listener");
    const int receiveBuffer = 8192;
    Require(setsockopt(listener, SOL_SOCKET, SO_RCVBUF, &receiveBuffer, sizeof(receiveBuffer)) == 0,
            "cannot set loopback receive buffer");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    Require(bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 &&
            listen(listener, 1) == 0 && fcntl(listener, F_SETFL, O_NONBLOCK) == 0,
            "cannot bind loopback listener");
    socklen_t addressSize = sizeof(address);
    Require(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &addressSize) == 0,
            "cannot read loopback port");

    const VPGUID guid{"FlowRegression"};
    VPTCPDATA protocol{};
    protocol.serverAddress = address.sin_addr.s_addr;
    protocol.wellKnownPort = ntohs(address.sin_port);
    const VPHANDLE vp = vpStartup(1, &guid, 32, 32, VPT_TCP, &protocol);
    Require(vp != nullptr, "cannot start VDMPlay TCP");
    VPSESSIONID game{};
    std::memcpy(game.machineAddress, &address.sin_addr, sizeof(address.sin_addr));
    std::memcpy(game.machineAddress + sizeof(address.sin_addr), &address.sin_port, sizeof(address.sin_port));
    char player[256] = "Flow test";
    HWND window = reinterpret_cast<HWND>(1);
    const VPSESSIONHANDLE session = vpJoinSession(vp, window, &game, player, 0, nullptr);
    Require(session != nullptr, "cannot start loopback game dial");

    int peer = -1;
    std::array<char, 4096> input{};
    bool joined = false;
    for (int pass = 0; pass < 100 && !joined; ++pass) {
        vpPumpNet(5);
        if (peer < 0) {
            peer = accept(listener, nullptr, nullptr);
            if (peer >= 0)
                Require(fcntl(peer, F_SETFL, O_NONBLOCK) == 0, "cannot configure loopback peer");
        }
        if (peer >= 0)
            joined = recv(peer, input.data(), input.size(), 0) > 0;
    }
    Require(joined, "loopback peer did not receive the join request");

    bool stopped = false;
    alignas(VPMSGHDR) std::array<char, VP_MAXSENDDATA> frame{};
    for (int count = 0; count < 2000 && !stopped; ++count) {
        Require(vpSendData(session, VP_SESSIONSERVER, VP_FIRSTPLAYER,
                           frame.data(), frame.size(), VP_MUSTDELIVER, nullptr),
                "reliable send failed before backpressure");
        stopped = TakeFlowMessage(WM_VPFLOWOFF);
    }
    Require(stopped, "TCP send queue never suspended the producer");

    bool resumed = false;
    for (int pass = 0; pass < 1000 && !resumed; ++pass) {
        while (recv(peer, input.data(), input.size(), 0) > 0) {}
        vpPumpNet(5);
        resumed = TakeFlowMessage(WM_VPFLOWON);
    }
    Require(resumed, "writable events drained TCP without resuming the producer");

    vpCloseSession(session, nullptr);
    vpCleanup(vp);
    close(peer);
    close(listener);
    return 0;
}
