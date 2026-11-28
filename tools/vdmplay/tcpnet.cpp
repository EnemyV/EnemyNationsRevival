#include "tcpnet.h"
#include "datagram.h"
#include "stdafx.h"
#include "tdlog.h"
#include "vpwinsk.h"
#include <ctype.h>
#ifndef _WIN32
#include "vp_netpump_posix.h"
#endif

#ifdef _WIN32
// Adapter enumeration for the advertised-address VPN guard (CTcpNet ctor):
// GetAdaptersAddresses classifies tunnel/PPP interfaces the routed UDP probe
// cannot distinguish from real NICs.
#include <iphlpapi.h>
#pragma comment( lib, "iphlpapi.lib" )
#endif

// Address-length out-param type for getsockname/getpeername/recvfrom. POSIX
// requires socklen_t*; Win32 winsock 1.1 uses int*. Portable typedef so the
// same call sites compile on all three platforms — clang (unlike gcc's
// -fpermissive) hard-errors on int*/socklen_t* mismatch.
#ifdef _WIN32
typedef int       vp_socklen_t;
#else
typedef socklen_t vp_socklen_t;
#endif

// Join-leg diagnostics gate (mirrors vpengine.cpp's JoinAddrLogOn): getenv-gated
// fprintf(stderr) so Listen()'s silent failure path surfaces on a POSIX Release
// build (the session Log() logger doesn't reach stderr there). Cached; default
// off => zero ship impact. Rides EN_NETTRACE so it shows in existing trace runs.
static int JoinAddrLogOn() {
    static int on = -1;
    if ( on < 0 ) on = ( getenv( "EN_JOINADDR" ) || getenv( "EN_NETTRACE" ) ) ? 1 : 0;
    return on;
}

static int netCount = 0;
static int gSimulateFrags = FALSE;
static int gSimulateFlow = FALSE;
static int gLogSocketFull = FALSE;

class SockBuf
{
public:
 char m_buf[VP_MAXSENDDATA];
 unsigned m_size;
 DWORD    m_err;
 DWORD    m_lastDataTime;
 
 DWORD  HasData(SOCKET s)
 {

  if (m_err)
   return 0;

  if (m_size < sizeof(WORD))
   FillBuf(s, sizeof(WORD) - m_size);

  if (m_err || m_size < sizeof(WORD))
   return 0;

  WORD pktLen;
  memcpy(&pktLen, m_buf, sizeof(pktLen));
  if (pktLen < sizeof(VPMSGHDR) || pktLen > sizeof(m_buf))
  {
   m_err = WSAEMSGSIZE;
   return 0;
  }

  if (m_size < pktLen)
  {
   FillBuf(s, pktLen - m_size);
  }
  
  if (m_err)
   return 0;

  if (m_size == pktLen)
   return m_size;
  else
   return 0;

 }

 DWORD GetData(void* buf, DWORD size)
 {

  if (m_err)
   return 0;

  if (m_size < (unsigned) size)
   size = m_size;

  if (size > 0)
  {
   memcpy(buf, m_buf, size);
   m_size = 0;
  }

  return size;
 }

 void FillBuf(SOCKET sock, unsigned size)
 {
  int s = recv(sock, m_buf + m_size, size, 0);
  DWORD err;

  if (s == SOCKET_ERROR) 
  {
   err = WSAGetLastError();
   if (err == WSAEWOULDBLOCK)
    return;

   m_err = err;
   return;
  }

  if (s > 0)
  {
   m_lastDataTime = GetCurrentTime();
   m_size += s;
  }
 }

 SockBuf() 
 {
  m_err = 0; m_size = 0; m_lastDataTime = 0;
 }
};




CTcpNet::CTCPLink::LinkMap  CTcpNet::CTCPLink::linkMap;


static BOOL winsockinit()
{
 WSADATA wsa;
 int err;

 err = WSAStartup(0x0101, &wsa);

 if (err != 0 || LOBYTE(wsa.wVersion) != 1 || HIBYTE(wsa.wVersion) != 1)
  return FALSE;

 return TRUE;
}

static unsigned short calcsum(LPCVOID data, DWORD dataSize)
{
 unsigned char* s = (unsigned char*) data;
 unsigned short chksum = 0;

 while(dataSize--)
  chksum += *s++;

 return chksum;
}



BOOL  CTcpNet::Supported()
{
    int err;
 BOOL doCleanup = FALSE;

 if (!vpLoadWinsockDll())
  return FALSE;


 SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
 BOOL result = FALSE;

 if (s == INVALID_SOCKET)
 {
  err = WSAGetLastError();

  if (err == WSANOTINITIALISED)
  {
   if (winsockinit())
   {  
    doCleanup = TRUE;
    s = socket(AF_INET, SOCK_DGRAM, 0);
   }
  }

 }
 
 
 if (s != INVALID_SOCKET)
 {
  result = TRUE;
  closesocket(s);
 }

 if (doCleanup)
  WSACleanup();

 vpUnloadWinsockDll();
 return result;
}

// given hostent structure and desired address index, copy the corresponding
// address into 'a'. If address index is GT length of the address list 
// use the first address in the list
static void selectAddress(LPVOID a, LPHOSTENT he, int aIndex)
{
 int aCount;

 // find the address list length
 for(aCount = 0; he->h_addr_list[aCount]; aCount++) ;

 if (aIndex >= aCount)
  aIndex = 0;

 _fmemcpy(a, he->h_addr_list[aIndex], he->h_length);
}



CTcpNet::CTcpNet(CTDLogger* log, u_short streamPort, u_short dgPort, u_short wellKnownPort, u_long serverAddr, LPCSTR srvAddrStr) :
 CNetInterface(log),
 m_wellKnownPort(htons(wellKnownPort)), m_listenLink(NULL), m_dgLink(NULL), 
 m_serverAddress(serverAddr), m_regAddr(NULL) 
{
 Log("CTcpNet::CTcpNet Entry");

 m_address.m_streamPort = htons(streamPort);
 m_address.m_dgPort = htons(dgPort);
 m_serverPort = m_wellKnownPort;

    m_sockBufSize = vpFetchInt("TCP", "OBUFSIZE", 8)* 1024;
 gSimulateFrags = vpFetchInt("TCP", "SimFrag", 0);
 gSimulateFlow = vpFetchInt("TCP", "SimFlow", 0);
 gLogSocketFull = vpFetchInt("TCP", "LogSocketFull", 0);
 m_lastKeekTime = 0;
 
 netCount++;

 if (netCount == 1)
 {
  WSADATA wsa;
     int err;
  err = WSAStartup(0x0101, &wsa);

  if (err != 0 || LOBYTE(wsa.wVersion) != 1 || HIBYTE(wsa.wVersion) != 1)
  {
   VPTRACE(("Wrong WINSOCK Version"));
   Log("CTcpNet:: CTcpNet - error initializing winsock"); 
   SetError(VPNET_ERR_INIT, err);
  }
  else
   SetError(0);   
 }

 if (!m_serverAddress && srvAddrStr)
 {
  tcpaddress_s addr;

  m_serverAddress = 0;
 
  Log("CTcpNet::CTcpNet Before TranslateStringAddress");

  if (TCPAddress::TranslateAddressString(addr, srvAddrStr))
  {
   m_serverAddress = addr.m_stationAddress.s_addr;
    m_serverPort = addr.m_dgPort;
   if (!m_serverPort)
    // Symmetric to the host-register fix: the server-LOOKUP target (sEnumREQ to iserve,
    // MakeServerLookupAddress) must default a portless ServerAddress to the REGISTRATION
    // well-known port 1707, NOT the host's TCP session port (m_wellKnownPort=2346). The ini
    // strips ":1707", so ServerAddress always arrives portless; defaulting to 2346 made the
    // client query iserve on the wrong port (a registered game would never be found via iserve).
    // 1707 == DEF_IPX_PORT (base.h); literal here to avoid base.h->MFC drag on MSVC.
    m_serverPort = htons(1707);
  }

  Log("CTcpNet::CTcpNet After TranslateStringAddress");


 }

 if (!m_serverAddress)
  m_serverAddress = INADDR_BROADCAST;

 { static int nt=-1; if(nt<0) nt=getenv("EN_NETTRACE")?1:0;
   if(nt) fprintf(stderr,"[nettrace] CTcpNet ctor: serverAddr_param=0x%lx srvAddrStr=%s -> m_serverAddress=0x%lx m_serverPort=%u\n",
                  (unsigned long)serverAddr,(srvAddrStr?srvAddrStr:"(null)"),(unsigned long)m_serverAddress,(unsigned)ntohs(m_serverPort)); }

 int aIndex = vpFetchInt("TCP", "AddressIndex", 0);

 // [TCP] LocalAddress=x.x.x.x — explicit override of the ADVERTISED station
 // address. The auto-probe below asks the routing table which local IP reaches
 // the internet; with a VPN up that's the tunnel IP (e.g. NordVPN 10.5.0.2),
 // which other machines cannot connect to, so joiners see the session but the
 // TCP join silently dies. Sockets bind INADDR_ANY regardless, so pinning the
 // LAN IP here only changes what gets published to iserve/joiners.
 char sLocalOverride[64] = { 0 };
 vpFetchString( "TCP", "LocalAddress", "", sLocalOverride, sizeof( sLocalOverride ) - 1 );
 if ( sLocalOverride[0] )
 {
  u_long ov = inet_addr( sLocalOverride );
  if ( ov != INADDR_NONE && ov != 0 )
  {
   m_address.m_stationAddress.s_addr = ov;
   return;
  }
  Log( "CTcpNet::CTcpNet ignoring bad [TCP] LocalAddress" );
 }

 // Determine our local station address (for advertising to clients). The legacy
 // path here was gethostname() + gethostbyname(), which on a VPN/NAT machine can
 // STALL FOR SECONDS in the DNS resolver (suffix devolution, dead DNS servers) —
 // and it was paid on EVERY OpenServer/OpenClient, so "Starting network game..."
 // hung. We now resolve once, cache it process-wide, and use a DNS-free fast path
 // (ask the routing table which local IPv4 it would use). gethostbyname remains a
 // fallback and is still used when AddressIndex != 0 (explicit NIC selection).
 static u_long s_cachedStation = 0;

 if ( s_cachedStation != 0 && aIndex == 0 )
 {
  m_address.m_stationAddress.s_addr = s_cachedStation;
 }
 else
 {
  u_long fast = 0;

  if ( aIndex == 0 )
  {
   // No DNS: "connect" a UDP socket to a dummy off-link address and read back
   // the local endpoint the OS picked. No packets are sent for a UDP connect.
   SOCKET us = socket( AF_INET, SOCK_DGRAM, 0 );
   if ( us != INVALID_SOCKET )
   {
    sockaddr_in probe;
    probe.sin_family = AF_INET;
    probe.sin_port = htons( 53 );
    probe.sin_addr.s_addr = inet_addr( "8.8.8.8" );
    if ( connect( us, (sockaddr*)&probe, sizeof( probe ) ) == 0 )
    {
     sockaddr_in local;
     vp_socklen_t len = sizeof( local );
     if ( getsockname( us, (sockaddr*)&local, &len ) == 0 &&
          local.sin_addr.s_addr != 0 &&
          local.sin_addr.s_addr != htonl( INADDR_LOOPBACK ) )
      fast = local.sin_addr.s_addr;
    }
    closesocket( us );
   }

#ifdef _WIN32
   // VPN guard (2026-08-09 MP regression root): the routed probe above returns the
   // interface of the DEFAULT ROUTE, which under a VPN is the tunnel IP (observed:
   // NordVPN 10.5.0.2). That address is unreachable for every peer, so a host
   // advertising it registers fine with the iserve and is then undialable — joiners
   // sit in a lobby with no session traffic. The [TCP] LocalAddress ini pin was the
   // hand workaround; this removes the need for it: enumerate real adapters and
   // accept the probe result only if it belongs to a non-tunnel, non-PPP, up
   // interface — otherwise advertise the first such interface's IPv4 instead.
   // Sockets still bind INADDR_ANY; only the PUBLISHED address changes.
   {
    ULONG asz = 16 * 1024;
    IP_ADAPTER_ADDRESSES* pAdp = (IP_ADAPTER_ADDRESSES*)malloc( asz );
    if ( pAdp != NULL )
    {
     ULONG r = GetAdaptersAddresses( AF_INET,
                                     GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                     GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_FRIENDLY_NAME,
                                     NULL, pAdp, &asz );
     if ( r == ERROR_BUFFER_OVERFLOW )
     {
      IP_ADAPTER_ADDRESSES* pAdp2 = (IP_ADAPTER_ADDRESSES*)realloc( pAdp, asz );
      if ( pAdp2 != NULL )
      {
       pAdp = pAdp2;
       r = GetAdaptersAddresses( AF_INET,
                                 GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                 GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_FRIENDLY_NAME,
                                 NULL, pAdp, &asz );
      }
     }
     if ( r == NO_ERROR )
     {
      u_long firstReal = 0;
      int probeIsReal = 0;
      for ( IP_ADAPTER_ADDRESSES* a = pAdp; a != NULL; a = a->Next )
      {
       if ( a->OperStatus != IfOperStatusUp )
        continue;
       if ( a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP ||
            a->IfType == IF_TYPE_SOFTWARE_LOOPBACK )
        continue;
       for ( IP_ADAPTER_UNICAST_ADDRESS* u = a->FirstUnicastAddress; u != NULL; u = u->Next )
       {
        if ( u->Address.lpSockaddr == NULL ||
             u->Address.lpSockaddr->sa_family != AF_INET )
         continue;
        u_long ip = ( (sockaddr_in*)u->Address.lpSockaddr )->sin_addr.s_addr;
        if ( ip == 0 || ip == htonl( INADDR_LOOPBACK ) )
         continue;
        if ( fast != 0 && ip == fast )
         probeIsReal = 1;
        if ( firstReal == 0 )
         firstReal = ip;
       }
      }
      if ( ( fast == 0 || !probeIsReal ) && firstReal != 0 )
      {
       Log( "CTcpNet::CTcpNet probe address is a tunnel/virtual interface - advertising a real adapter instead" );
       fast = firstReal;
      }
     }
     free( pAdp );
    }
   }
#endif
  }

  if ( fast != 0 )
  {
   m_address.m_stationAddress.s_addr = fast;
  }
  else
  {
   // Fallback: legacy DNS path (honours AddressIndex, or if the fast path failed).
   char hname[256];
   if ( SOCKET_ERROR == gethostname( hname, sizeof( hname ) ) )
   {
    DWORD err = WSAGetLastError();
    VPTRACE( ( "gethostname returns error %d", err ) );
    Log( "CTcpNet::CTcpNet gethostname returns error" );
    SetError( VPNET_ERR_INIT, err );
    return;
   }

   LPHOSTENT he = gethostbyname( hname );
   Log( "CTcpNet::CTcpNet After gethostbyname" );
   if ( !he )
   {
    DWORD wsErr = WSAGetLastError();
    Log( "CTcpNet::CTcpNet gethostbyname returns error" );
    SetError( VPNET_ERR_INIT, wsErr );
    return;
   }
   selectAddress( &m_address.m_stationAddress, he, aIndex );
  }

  if ( aIndex == 0 )
   s_cachedStation = m_address.m_stationAddress.s_addr;
 }

 char* p = inet_ntoa(m_address.m_stationAddress);

}




// address string has a folowing format:  hostpart:streamPort,datagramPort
BOOL CTcpNet::TCPAddress::extractHostPart(LPSTR hostPart, size_t len, LPCSTR addrString)
{
  LPCSTR sep = strchr(addrString, ':');

 if (!sep)
 {
   if (len >= (strlen(addrString)+1))
  {
   strcpy(hostPart, addrString);
  }
  else
   return FALSE;
 }
 else
 {
  size_t sLen = sep - addrString;
   
  if (len >= (sLen+1))
  {
   strncpy(hostPart, addrString, sLen);
   hostPart[sLen] = 0;
  }
  else
   return FALSE;
 }

 return TRUE;

}

// address string has a folowing format:  hostpart:streamPort,datagramPort
void CTcpNet::TCPAddress::extractPortPart(tcpaddress_s &addr, LPCSTR addrString)
{
  LPCSTR sep = strchr(addrString, ':');
 char digits[16];
 int i;
 
 if (sep)
 {
  sep++;
  i = 0;

  while(isdigit(*sep))
  {
   digits[i++] = *sep++;
  }
  digits[i] = 0;
  addr.m_streamPort = htons(atoi(digits));

  if (*sep == ',')
  {

    sep++;
   i = 0;

   while(isdigit(*sep))
   {
    digits[i++] = *sep++;
   }

   digits[i] = 0;
   addr.m_dgPort = htons(atoi(digits));
  }

 }

 
}

// Parse the address of the type  hostpart:streamport,datagramport
// Where hostpart can be either dotted decimal IP address  or DNS name
// and the :streamport,datagramport are optional
BOOL CTcpNet::TCPAddress::TranslateAddressString(tcpaddress_s &addr, LPCSTR addrString)
{
 size_t validLen;
 char hostpart[128];

 addr.m_stationAddress.s_addr = 0;
 addr.m_streamPort = 0;
 addr.m_dgPort = 0;  

 if (!extractHostPart(hostpart, sizeof(hostpart), addrString))
  return FALSE;


 validLen = strspn(addrString, "0123456789.:,");

 if (validLen == strlen(addrString))
 {
  addr.m_stationAddress.s_addr = inet_addr(hostpart);
  if (addr.m_stationAddress.s_addr == INADDR_NONE)
   // Malformed dotted address (e.g. "54.219.190."): inet_addr's failure value is
   // bit-identical to INADDR_BROADCAST, so an unchecked assignment here silently
   // turned a typo into a LAN broadcast instead of a rejected address. A genuinely
   // empty addrString still ends up broadcasting, via the caller's own "no server
   // address configured" fallback -- unaffected by this check.
   return FALSE;
 }
 else if (lstrcmpi(hostpart, "localhost") == 0)
 {
  // Resolve "localhost" to loopback WITHOUT the DNS resolver. On VPN/NAT boxes
  // gethostbyname can stall for seconds (DNS suffix devolution / dead servers),
  // even for localhost — which made "Starting network game" and "Searching for
  // games" hang. inet_addr/loopback is instant.
  addr.m_stationAddress.s_addr = htonl(INADDR_LOOPBACK);
 }
 else
 {
  LPHOSTENT  he = gethostbyname(hostpart);

  if (!he)
  {
   VPTRACE(("Can't find host: %s\n", hostpart));
   return FALSE;
  }

  _fmemcpy(&addr.m_stationAddress, he->h_addr, he->h_length);
 }

 extractPortPart(addr, addrString);
 return TRUE;

}

CNetAddress* CTcpNet::MakeAddressFromString(LPCSTR addrString)
{
 tcpaddress_s  addr;

 if (addrString && TCPAddress::TranslateAddressString(addr, addrString))
   return MakeAddressObject(addr.m_stationAddress.s_addr, addr.m_streamPort, addr.m_dgPort);
 else
  return NULL;


}

// Exported parse-only check (see vdmplay.h) — same TranslateAddressString the
// TCP transport itself uses, exposed so a caller can validate a typed address
// before persisting it, without needing an open session/handle. extern "C"
// here to match the linkage of the vdmplay.h declaration (its extern "C" block).
extern "C" BOOL VPAPI vpValidateAddressString(LPCSTR addrString)
{
 tcpaddress_s addr;
 return addrString && CTcpNet::TCPAddress::TranslateAddressString(addr, addrString);
}

void CTcpNet::SetRegistrationAddress(LPCSTR addr)
{
 if (m_regAddr)
 {       
  m_regAddr->Unref();
 }
 TCPAddress* ta = (TCPAddress*) MakeAddressFromString(addr);
 m_regAddr = ta;
 // A portless registration address must default to the REGISTRATION well-known port
 // (1707, the legacy reg port iserve listens on) — NOT the host's TCP SESSION port
 // (m_wellKnownPort, 2346). The ini reader strips the ":1707" suffix, so a configured
 // RegistrationAddress=<ip>:1707 always arrives here portless; defaulting to the session
 // port made the host register to its own :2346 (where no reg server listens) while iserve
 // on :1707 saw nothing -> "serving 0". Confirmed via EN_ISERVE_LOG host traces (linux2
 // loopback @2c5c2397, 2026-06-25): read='127.0.0.1' -> m_registrationAddress=...:2346.
 // 1707 == DEF_IPX_PORT (base.h); kept as a literal here to avoid dragging base.h->MFC on MSVC.
 static const unsigned short REG_WELLKNOWN_PORT = 1707;
 if (ta && !ta->m_addr.m_dgPort)
  ta->m_addr.m_dgPort = htons(REG_WELLKNOWN_PORT);

 if (ta)
 {
  char buf[128];

  strcpy(buf, "CTCPNet::RegAddr ");

  int len = strlen(buf);
  ta->GetPrintForm(buf+len, sizeof(buf)-len);
  Log(buf);
 }
 else
 {
    Log("CTCPNet  NULL reg addr");
 }

}


CNetLink* CTcpNet::MakeSafeLink(CNetAddress* addr, LPVOID userData)
{
 
 TCPAddress& a = *(TCPAddress*) addr;
 DWORD err = 0;

 SOCKET s = socket(AF_INET, SOCK_STREAM, 0);

 if (s == INVALID_SOCKET)
 {
  err = WSAGetLastError();
  Log("CTcpNet::MakesfeLink - error creating socket");
  SetError(VPNET_ERR_WSOCK, err);
  VPTRACE(("MakeSafeLink socket creation error %d", err));  
  
  return NULL;
 }


 SOCKADDR_IN  sin;

 sin.sin_family = AF_INET;
 sin.sin_port = a.m_addr.m_streamPort;
 sin.sin_addr = a.m_addr.m_stationAddress;


 BOOL on = TRUE;
#if 0
 err = setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (LPSTR) &on, sizeof(on)); 
#endif
 ConfigureSocket(s, FD_CONNECT|FD_CLOSE|FD_READ|FD_WRITE);


 int r = connect(s, (sockaddr*) &sin, sizeof(sin));

 LinkState st = CONNECTED;
 
 if (r == SOCKET_ERROR)
 {
  
  // A non-blocking connect() reports "in progress" differently per stack: Win
  // winsock returns WSAEWOULDBLOCK, but POSIX/BSD returns EINPROGRESS (== our
  // WSAEINPROGRESS, a DIFFERENT value from EWOULDBLOCK). The original check only
  // accepted WSAEWOULDBLOCK, so on POSIX the normal in-progress connect was
  // treated as a hard error -> MakeSafeLink returned NULL -> m_serverWS NULL ->
  // the 2-VM join couldn't send (linux2's gdb). Accept both.
  if ((err = WSAGetLastError()) != WSAEWOULDBLOCK && err != WSAEINPROGRESS)
  {
   VPTRACE(("connect error %d on %08x", err, s));
   Log("CTcpNet::MakesafeLink - error connecting socket");
   SetError(VPNET_ERR_WSOCK, err);
   closesocket(s);
   return NULL;
  }
  
  st = CONNECTING;

 } 

#if USE_LOCALHOST
 // This call uses to overcome IntraTask test case problem on Windows NT
 ConfigureSocket(s, FD_CLOSE|FD_READ|FD_WRITE);
#endif

 CTCPLink* l = new CTCPLink(s, st, this, userData);

 if (!l)
 {
  Log("CtcpNet::MakeSafeLiink - No memory for the link object");
  SetError(VPNET_ERR_NOMEM);
  VPTRACE(("MakeSafeLink:: Failed to create CTCPLink Object"));
  closesocket(s);
 }
 
    return l;
}


CNetLink* CTcpNet::MakeUnsafeLink(LPVOID userData)
{

 if (m_dgLink)
 {
  m_dgLink->Ref();
  return m_dgLink;
 }

 SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);


 if (s == INVALID_SOCKET)
 {
  Log("CTcpNet::MakeunsafeLink - error creating socket");
  SetError(VPNET_ERR_WSOCK, WSAGetLastError());
  return NULL;
 }


 BOOL trueValue = TRUE;
 setsockopt(s, SOL_SOCKET, SO_BROADCAST, (LPCSTR) &trueValue,  sizeof(trueValue));

 ConfigureSocket(s, FD_READ|FD_WRITE);


 CTCPLink* l = new CTCPLink(s, DG, this, userData);

 if (!l)
 {
  Log("CtcpNet::MakeUnsafeLiink - No memory for the link object");
  SetError(VPNET_ERR_NOMEM);
  VPTRACE(("MakeUnsafeLink:: Failed to create CTCPLink Object"));
  closesocket(s);
 }
  

 
    return l;
}


CTcpNet::CTCPLink*  CTcpNet::AcceptLink()
{

 SOCKET s = accept(m_listenLink->m_socket, NULL, NULL);


 if (s != INVALID_SOCKET)
 {
  CTCPLink* l = new CTCPLink(s, CONNECTED, this, NULL);

  if (!l)
  {
   Log("CtcpNet::AcceptLink - No memory for the link object");
   SetError(VPNET_ERR_NOMEM);
  }

  BOOL on = TRUE;
#if 0
  DWORD err = setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (LPSTR) &on, sizeof(on));
#endif

  ConfigureSocket(s, FD_READ|FD_WRITE|FD_CLOSE);

  return l;
  }

  DWORD err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK)
   return NULL;
  
  Log("CtcpNet::AcceptLink - error accepting link");
  SetError(VPNET_ERR_WSOCK, err);

  return NULL;
}

  


CTcpNet::CTCPLink* CTcpNet::MakeListenLink()
{

 SOCKET s = socket(AF_INET, SOCK_STREAM, 0);

 if (s == INVALID_SOCKET)
 {
  Log("CtcpNet::MakeListenLink - cannt't create socket");

  SetError(VPNET_ERR_WSOCK, WSAGetLastError());
  return NULL;
 }

 ConfigureSocket(s, FD_ACCEPT);


 CTCPLink* l = new CTCPLink(s, CONNECTING, this, NULL);

 if (!l)
 {
  Log("CtcpNet::MakeListenLink - No memory for the link object");
  VPTRACE(("MakeListenLink:: Failed to create CTCPLink Object"));  
  closesocket(s);
 }

 
    return l;
}


BOOL CTcpNet::Listen(BOOL streamListen, BOOL serverMode)
{
 // Join-leg diag: which step of Listen() fails (the silent path behind a NULL
 // MakeRemoteSession / vpJoinSession). EADDRINUSE on the dg-bind would confirm
 // the join session re-binds the enum's still-open datagram port (m_net/CTcpNet
 // is shared enum<->join, and the enum's Listen left m_address.m_dgPort = its
 // bound ephemeral port). Gated by EN_JOINADDR/EN_NETTRACE => zero ship impact.
 const char* failStep = "?";
 (void) failStep;

 m_dgLink = (CTCPLink*) MakeUnsafeLink();

 if (!m_dgLink)
 {
  if (JoinAddrLogOn())
   fprintf(stderr,"[join-addr] CTcpNet::Listen FAILED at MakeUnsafeLink(dg) (streamListen=%d,serverMode=%d)\n",(int)streamListen,(int)serverMode);
  return FALSE;
 }


 sockaddr_in sin;
 vp_socklen_t namelen = sizeof(sin);

 if (serverMode)
  m_address.m_dgPort = m_wellKnownPort;

 // Bind the discovery (datagram) and stream-listen sockets to INADDR_ANY so the
 // host is reachable on EVERY local interface — loopback (localhost / 127.0.0.1),
 // LAN, and same-router/NAT addresses — not just the single LAN IP gethostbyname
 // happened to return. Previously these bound to m_stationAddress, so a client
 // connecting to "localhost" never reached a host bound to its LAN IP.
 // We keep m_stationAddress as the real IP below (for advertising to clients),
 // rather than the 0.0.0.0 that getsockname() reports for an INADDR_ANY bind.
 in_addr realStation = m_address.m_stationAddress;

 // P0.2 (NAT plan): pinned stream port state. Declared up here (vacuous init)
 // because the dg-bind `goto handleerr` below would otherwise jump past them.
 u_short pinBase;
 int     pinTry;
 BOOL    pinBound;

 sin.sin_family = AF_INET;
 sin.sin_addr.s_addr = INADDR_ANY;
 sin.sin_port = m_address.m_dgPort;


 if (bind(m_dgLink->m_socket, (sockaddr*) &sin, sizeof(sin)))
  { failStep = "bind(dg)"; goto handleerr; }

// ConfigureSocket(m_dgLink->m_socket, FD_READ|FD_WRITE);

 if (streamListen)
 {
  m_listenLink = MakeListenLink();

  if (!m_listenLink)
   { failStep = "MakeListenLink(stream)"; goto nonwsaerr; }

  // P0.2 (NAT plan): pin the stream listener to a KNOWN port instead of the
  // legacy ephemeral bind(0). An ephemeral session port changes every launch,
  // so neither a router port-forward, nor UPnP, nor TCP hole-punching can ever
  // target it — pinning is a prerequisite for every NAT-traversal option (see
  // docs/plans/nat-holepunch-iserve-feasibility.md P0.2). Default 2347 (dg is
  // 2346), [TCP] StreamPort overrides, +1..+15 retried so several instances on
  // one box (loopback tests) coexist, and 0/failure falls back to the legacy
  // ephemeral bind — never fails harder than the old code. The bound port is
  // read back via getsockname below and advertised in the sessionId as before.
  sin.sin_addr.s_addr = INADDR_ANY;
  pinBound = FALSE;
  pinBase = (u_short) vpFetchInt("TCP", "StreamPort", 2347);
  if (pinBase)
  {
   for (pinTry = 0; pinTry < 16; pinTry++)
   {
    sin.sin_port = htons((u_short)(pinBase + pinTry));
    if (bind(m_listenLink->m_socket, (sockaddr*) &sin, sizeof(sin)) == 0)
     { pinBound = TRUE; break; }
   }
   if (!pinBound && JoinAddrLogOn())
    fprintf(stderr,"[join-addr] CTcpNet::Listen pinned stream ports %u..%u all taken -> ephemeral fallback\n",
            (unsigned)pinBase, (unsigned)(pinBase+15));
  }
  if (!pinBound)
  {
   sin.sin_port = 0;
   if (bind(m_listenLink->m_socket, (sockaddr*) &sin, sizeof(sin)))
    { failStep = "bind(stream)"; goto handleerr; }
  }

  if (listen(m_listenLink->m_socket, 5))
   { failStep = "listen(stream)"; goto handleerr; }

  if (getsockname(m_listenLink->m_socket, (sockaddr*) &sin, &namelen))
   { failStep = "getsockname(stream)"; goto handleerr; }

    m_address.m_streamPort = sin.sin_port;
  }

 if (getsockname(m_dgLink->m_socket, (sockaddr*) &sin, &namelen))
  { failStep = "getsockname(dg)"; goto handleerr; }

   m_address.m_dgPort = sin.sin_port;
 // Keep the real station address for advertising — NOT the 0.0.0.0 an
 // INADDR_ANY bind reports.
 m_address.m_stationAddress = realStation;


 return TRUE;

handleerr:

 SetError(VPNET_ERR_WSOCK, WSAGetLastError());

nonwsaerr:
 if (JoinAddrLogOn())
  fprintf(stderr,"[join-addr] CTcpNet::Listen FAILED at %s err=%d dgPort=%u streamListen=%d serverMode=%d (EADDRINUSE here ⇒ join re-binds the enum's still-open dg port)\n",
          failStep, (int)WSAGetLastError(), (unsigned)ntohs(m_address.m_dgPort), (int)streamListen, (int)serverMode);

 if(m_dgLink)
  m_dgLink->Unref();
 
 m_dgLink = NULL;
 
 if (m_listenLink)
  m_listenLink->Unref();

 m_listenLink = NULL;
 return FALSE;


}


// TCP-enum (phase-1, mac 2026-06-26): give a reg server a TCP listener on the
// well-known port (1707) so a client's directed enum/query can arrive over a TCP
// connection — CRegisterySession::ProcessSafeData dispatches it (SenumREQ -> OnSenumREQ,
// reply over the same TCP link). Bound to the KNOWN well-known port (NOT the ephemeral
// :0 the streamListen path uses for game hosts, whose session port is advertised via
// enum) so a client can reach it. Reuses MakeListenLink (SOCK_STREAM + FD_ACCEPT), so
// accepts flow through the existing AcceptLink -> OnAccept -> ProcessSafeData path.
// ADDITIVE: the UDP datagram enum socket (bound in Listen) is untouched and stays the
// default; this only ADDS a parallel TCP acceptor on the same port.
BOOL CTcpNet::EnableStreamEnumListener()
{
 if (m_listenLink)            // already have a stream listener — nothing to do
  return TRUE;

 m_listenLink = MakeListenLink();   // SOCK_STREAM socket + ConfigureSocket(FD_ACCEPT)
 if (!m_listenLink)
  return FALSE;

 sockaddr_in sin;
 memset(&sin, 0, sizeof(sin));
 sin.sin_family      = AF_INET;
 sin.sin_addr.s_addr = INADDR_ANY;
 sin.sin_port        = m_wellKnownPort;   // network order, the reg well-known port (:1707)

 if (bind(m_listenLink->m_socket, (sockaddr*) &sin, sizeof(sin)))
 {
  SetError(VPNET_ERR_WSOCK, WSAGetLastError());
  m_listenLink->Unref();
  m_listenLink = NULL;
  return FALSE;
 }

 if (listen(m_listenLink->m_socket, 5))
 {
  SetError(VPNET_ERR_WSOCK, WSAGetLastError());
  m_listenLink->Unref();
  m_listenLink = NULL;
  return FALSE;
 }

 return TRUE;
}



void CTcpNet::BecomeDeef()
{
 if (m_listenLink)
 {
  delete m_listenLink;
  m_listenLink = NULL;

 }

 
 if (m_dgLink)
    ConfigureSocket(m_dgLink->m_socket, FD_WRITE);
   

}

BOOL CTcpNet::IsServerSeen(LPVPNETADDRESS addr)
{
 if (m_serverSeen)
 {
  tcpaddress_s* ta = (tcpaddress_s*) addr;
  
  if (ta)
  {
   ta->m_stationAddress.s_addr = m_matchedAddress;
   ta->m_dgPort = m_matchedPort;
   ta->m_streamPort = 0;
  }
  return TRUE;
 }

 return FALSE;
}


void CTcpNet::Cleanup()
{
 delete m_listenLink;
 delete m_dgLink;


 m_listenLink = 0;
 m_dgLink = 0;
 m_address.m_dgPort = 0;
 m_address.m_streamPort = 0;
 CNetInterface::Cleanup();
}


CTcpNet::~CTcpNet()
{

 delete m_listenLink;
 delete m_dgLink;
 delete m_regAddr;  

 if (netCount-- == 1)
 {
  WSACleanup();
 }

}

CTcpNet::CTCPLink::CTCPLink(SOCKET sock, 
       LinkState state, 
       CTcpNet* net, 
       LPVOID userData) : 
CNetLink(net, userData),  m_socket(sock), m_state(state),
m_inBuffer(NULL), m_inIndex(0), m_nextDgramSeqNum(0), m_nextDgramToSend(0)
{
    linkMap.Insert(this);

#if USE_SOCKBUF
  if (m_state != DG)
  {
   m_inBuffer = new SockBuf;
  }
#endif
}

   
CTcpNet::CTCPLink::~CTCPLink() 
{
 char logBuf[128];

 wsprintf(logBuf, "CTcpLink::Closing link %08lx socket %u",
  this, m_socket);
 Log(logBuf);
  closesocket(m_socket); 
 linkMap.Remove(this);
#if USE_SOCKBUF
 delete m_inBuffer;
#else
 delete [] m_inBuffer;
#endif
 }


BOOL CTcpNet::CTCPLink::EnqueueData(LPVOID data, DWORD dataSize, BOOL pfx)
{
 if (dataSize > VP_MAXSENDDATA - (pfx ? sizeof(WORD) : 0))
  return FALSE;

 Datagram* d = new Datagram(data, (WORD) dataSize, pfx);

 if (!d)
 {
  Log("CTcpLink::Enqueue data - no memory for datagram object");
  SetError(VPNET_ERR_NOMEM);
  return FALSE;
 }

 if (!d->Ok())
 {
  delete d;
  Log("CTcpLink::Enqueue data - no memory for datagram object");
  SetError(VPNET_ERR_NOMEM);
  return FALSE;
 }

 d->SetSeq(m_nextDgramSeqNum++);
 d->SetSum(calcsum(data, dataSize));
 m_queue.Add(d);
 if (m_state == CONNECTED)
 {
#ifndef _WIN32
  vpNetSelectArmWrite(m_socket);
#endif
  m_net->SuspendHost();
 }

 return TRUE;
}






CNetAddress* CTcpNet::CTCPLink::GetRemoteAddress()
{
 if (m_state != CONNECTED)
  return NULL;

    sockaddr_in   sin;
 vp_socklen_t  namelen = sizeof(sin);
 
 int err = getpeername(m_socket, (sockaddr*) &sin, &namelen);

 if (!err)
 {
  
  TCPAddress* a = new TCPAddress(sin.sin_addr.s_addr, sin.sin_port, 0);
  if (!a)
  {
   Log("CTCPLink::GetRemoteAddress - no memory for address object");
   SetError(VPNET_ERR_NOMEM);
   return NULL;
  }
  return a;
 }


 Log("CTCPLink::GetRemoteAddress - getpeername gives error");
 SetError(VPNET_ERR_WSOCK, err = WSAGetLastError());
      
 VPTRACE(("getpeername error %d on %08x", err, m_socket));  
 

 return NULL;
}

#if USE_SOCKBUF
DWORD CTcpNet::CTCPLink::LastDataTime() const
{
 return m_inBuffer->m_lastDataTime;
}
#endif
 

CTcpNet::CTCPLink* CTcpNet::CTCPLink::LookupLink(SOCKET s)
{
 LinkIter iter(linkMap);
 CTCPLink*  l;

 while(NULL != (l = iter()))
 {
  if (l->m_socket == s)
   return l;
 }
    return NULL;
}

void CTcpNet::OnTimer()
{
 CTCPLink*  l;
 CTCPLink::LinkIter iter(CTCPLink::linkMap);
 BOOL allClear = TRUE;
 DWORD t = GetCurrentTime();
 BOOL needKeek = t - m_lastKeekTime > 1000;

 while(NULL != (l = iter()))
 {
  if (l->m_net != this || l->m_socket == INVALID_SOCKET)
   continue;

  if ((l->m_state == CONNECTED) && l->m_queue.Count())
  {
   l->SendWaitingData();
   if (allClear)
    allClear = l->m_queue.Count() == 0;

  }
  if (needKeek)
  {
   m_lastKeekTime = t;
   if ((l->m_state == CONNECTED) && (l->LastDataTime() - t > 1000))
    KeekNotifications(l->m_socket);
  }
 }

 if (allClear && HostIsBlocked())
  ResumeHost();
}


void CTcpNet::CheckFlow()
{

 if (!HostIsBlocked())
  return ;

 CTCPLink*  l;
 CTCPLink::LinkIter iter(CTCPLink::linkMap);

 while(NULL != (l = iter()))
 {
  if (l->m_net == this && l->m_state == CONNECTED &&
      l->m_socket != INVALID_SOCKET && l->m_queue.Count())
   return;
 }

 ResumeHost();
}


void CTcpNet::CTCPLink::SendWaitingData()
{
 char logBuf[128];

 if (m_socket == INVALID_SOCKET)
  return;

 m_queue.Lock();
 // Drain the queued batch while the nonblocking socket accepts it. An
 // arbitrary packet cap can leave a writable socket with an ever-growing
 // backlog and no new FD_WRITE edge. The snapshot bounds this call; partial
 // writes and WSAEWOULDBLOCK below retain the remainder for the next callback.
 const unsigned queued = m_queue.Count();
 unsigned maxSends = queued;
 
 Datagram* d;

 if (gLogSocketFull)
 {
  wsprintf(logBuf, 
   "CTcpLink::SendWaitingData(%d) %u packets pending",
   m_socket, m_queue.Count());
  Log(logBuf);
 }

  
 while(maxSends-- && (NULL != (d = m_queue.Get())))
 {
  LPVOID data = d->MoreData();
  WORD   size = d->DataSize();
  DWORD t = GetCurrentTime();

#ifdef WIN32
  if (IsBadWritePtr(data, size))
  {
   wsprintf(logBuf, "CtcpLink::SendWaitingData BadWritePtr %08lx size=%lu", 
    data, size);

   Log(logBuf);
   break;
  }
#endif
  
  if (d->GetSeq() != m_nextDgramToSend)
  {
   wsprintf(logBuf,
    "CtcpLink::SendWaitingData(%d): Seq error: d->seq = %lu, expected=%lu",
    m_socket, d->GetSeq(), m_nextDgramToSend);
   Log(logBuf);
   closesocket(m_socket);
   m_socket = INVALID_SOCKET;
   SetError(VPNET_ERR_LINK_LOST);
//   m_net->OnDisconnect(this);
   break;
  }

  // The checksum covers the stored packet, not just the unsent suffix. A
  // successful partial write advances m_offset without changing that packet.
  WORD chksum = calcsum(d->m_data, d->m_size);
  if (d->GetSum() != chksum)
  {
   wsprintf(logBuf, 
    "CtcpLink::SendWaitingData(%d): chksum error: seq = %lu, d->sum = %lu, expected=%lu",
    m_socket, d->GetSeq(), d->GetSum(), chksum);
   Log(logBuf);
   closesocket(m_socket);
   m_socket = INVALID_SOCKET;
   SetError(VPNET_ERR_LINK_LOST);

//   m_net->OnDisconnect(this);
   break;
  }
  int s = send(m_socket, (LPSTR) data, size, 0);

  if (s == SOCKET_ERROR) 
  {
   DWORD err = WSAGetLastError();
   if (err == WSAEWOULDBLOCK)
   {
    if (gLogSocketFull)
    {
     wsprintf(logBuf, 
     "CTcpLink::SendWaitingData(%d) socket FULL",
      m_socket);
     Log(logBuf);
    }
    m_queue.Insert(d);
#ifndef _WIN32
    vpNetSelectArmWrite(m_socket);
#endif
    break;
   }

   wsprintf(logBuf, 
    "CTcpLink::SendWaitingData(%d) send data - gives error",
    m_socket);
   Log(logBuf);
   SetError(VPNET_ERR_WSOCK, err);
   VPTRACE(("send error %d on %08x", err, m_socket));   
   // Check for connection loss
   // ....
   //
   break;
  }


  d->AddOffset((WORD) s);
  if (!d->Done())
  {
   wsprintf(logBuf, 
    "CTcpLink::SendWaitingData(%d) partial send", m_socket); 
   Log(logBuf);
   m_queue.Insert(d);
#ifndef _WIN32
   vpNetSelectArmWrite(m_socket);
#endif
   break;
  }

  if (gLogSocketFull || ((t - d->m_time) > 50))
  {

   wsprintf(logBuf, "CTcpNet::SendWaitingData(%d) delay %ld ms "
         "in data transmission", m_socket, t - d->m_time);
   Log(logBuf);
  }

  delete d;
  m_nextDgramToSend++;

 }
 
 m_queue.Unlock();
 // Notify the producer as soon as its connected queues drain. Waiting for
 // the network timer here stalls new sends even after the writable callback.
 if (queued && !m_queue.Count())
  m_net->CheckFlow();
}
  

static int doSend(SOCKET sock, LPSTR data, size_t size, int flags)
{
 int s;
 static size_t fragSize = 1;
 static BOOL doFrag = TRUE;

 if (gSimulateFrags)
 {
  if (doFrag)
  {
   if (fragSize < size)
   {
    size = fragSize;
    fragSize *= 2;
   }
   else
    fragSize = 1;
  }

  s = send(sock,  data, size, 0);
  doFrag = !doFrag;
 }
 else
 {
  s = send(sock,  data, size, 0);
 }

 return s;
}

BOOL CTcpNet::CTCPLink::Send(LPVOID data, DWORD dataSize, DWORD flags)
{
 VPASSERT(m_state != DG);
 char logBuf[128];

 if (!data || !dataSize || dataSize > VP_MAXSENDDATA)
  return FALSE;

 if (m_state == CONNECTING)
  return EnqueueData(data, dataSize, FALSE);

 if (m_queue.Count())
  return EnqueueData(data, dataSize, FALSE);

 int s;
#if 0 
 WORD  ds = (WORD) dataSize;
 s = send(m_socket, (LPSTR) &ds, sizeof(ds), 0);
 DWORD err;

 if (s == SOCKET_ERROR) 
 {
  err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK)
   return EnqueueData(data, dataSize, TRUE);

  VPTRACE(("CTCPLink::Send data size  on %08x returns error %d", m_socket, err));
  Log("CTCPLink::Send returns error");
  SetError(VPNET_ERR_WSOCK, err);
  return FALSE;
 }
#endif

 
 s = doSend(m_socket, (LPSTR) data, (size_t) dataSize, 0);
 DWORD err;

 if (s == SOCKET_ERROR) 
 {
  err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK)
  {
   wsprintf(logBuf, 
     "CTcpLink::Send(%d) socket FULL",
      m_socket);
   Log(logBuf);
   return EnqueueData(data, dataSize, FALSE);
  }

  VPTRACE(("CTCPLink::Send  on %08x returns error %d", m_socket, err));
  Log("CTCPLink::Send returns error");
  SetError(VPNET_ERR_WSOCK, err);
  return FALSE;
 }

 if (s < (int) (dataSize))
 {
  if (gSimulateFlow)
     return EnqueueData(s + (LPSTR) data, dataSize - (DWORD) s, FALSE);
  else
     return Send(s + (LPSTR) data, dataSize - (DWORD) s, flags);
 }

 return TRUE;
}


BOOL CTcpNet::CTCPLink::SendPendingConnectData(CNetLink& target)
{
 // Only a link still dialing is guaranteed to contain whole, unsent frames.
 if (m_state != CONNECTING)
  return TRUE;

 while (Datagram* d = m_queue.Get())
 {
  BOOL sent = target.Send(d->m_data, d->m_size, VP_MUSTDELIVER);
  delete d;
  if (!sent)
   return FALSE;
 }
 return TRUE;
}


BOOL CTcpNet::CTCPLink::SendTo(CNetAddress& na, LPVOID data, DWORD dataSize, DWORD flags)
{
 VPASSERT(m_state == DG);
 tcpaddress_s& ta = ((TCPAddress&)na).m_addr;
 sockaddr_in  sin;

 sin.sin_family = AF_INET;
 sin.sin_port = ta.m_dgPort;
 sin.sin_addr = ta.m_stationAddress;
 
 if (flags & VP_BROADCAST)
  sin.sin_addr.s_addr = INADDR_BROADCAST;
   

 

 int s = sendto(m_socket, (LPSTR) data, (size_t)dataSize, 0, (sockaddr*) &sin, sizeof(sin));

 DWORD err;

 if (s == SOCKET_ERROR) 
 {
  err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK)
   return TRUE;
  Log("CTcpLink::SendTo - sendto gives error");
  SetError(VPNET_ERR_WSOCK, err);
  return FALSE;
 }


 return TRUE;
}



DWORD CTcpNet::CTCPLink::Receive(LPVOID data, DWORD dataSize)
{
 VPASSERT(m_state != DG);
 
 if (m_state == CONNECTING)
  return 0;

#if USE_SOCKBUF
 if (m_err)
  return 0;

 return m_inBuffer->GetData(data, dataSize);

#else
 int s = recv(m_socket, (LPSTR) data, (size_t) dataSize, 0);
 DWORD err;

 if (s == SOCKET_ERROR) 
 {
  err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK)
   return 0;

  Log("CTcpLink::Receive -- recv - gives error");
  SetError(VPNET_ERR_WSOCK, err);
  return 0;
 }

 if (s == 0)
 {

  VPTRACE(("CTCPLink::Receive -- recv ZERO Bytes from %08x", m_socket)); 
  Log("CTcpLink::Receive -- got ZERO bytes from socket");
  return s;
  closesocket(m_socket);
  m_socket = INVALID_SOCKET;
  SetError(VPNET_ERR_LINK_LOST);
 }

 return s;
#endif
}



DWORD CTcpNet::CTCPLink::ReceiveFrom(LPVOID data, DWORD dataSize, CNetAddress& na)
{
 VPASSERT(m_state == DG);
    sockaddr_in sin;
 vp_socklen_t namelen = sizeof(sin);

 int s = recvfrom(m_socket, (LPSTR) data, (size_t)dataSize, 0, (sockaddr*) &sin, &namelen);
 DWORD err;

 if (s == SOCKET_ERROR) 
 {
  err = WSAGetLastError();
  if (err == WSAEWOULDBLOCK || err == WSAEMSGSIZE)
   return 0;

  SetError(VPNET_ERR_WSOCK, err);
  return 0;
 }

 if (s != 0)
 {
  TCPAddress& ta = (TCPAddress&) na;
  ta.m_addr.m_stationAddress = sin.sin_addr;
  ta.m_addr.m_dgPort = sin.sin_port;
  ta.m_addr.m_streamPort = 0;
  ((CTcpNet*)m_net)->MatchAddress(sin.sin_addr.s_addr, sin.sin_port);

 }

 return s;
}

DWORD CTcpNet::CTCPLink::HasData()
{
 DWORD byteCount = 0;

#if USE_SOCKBUF
 if (m_state == DG)
 {
  if (!ioctlsocket(m_socket, FIONREAD, &byteCount))
   return byteCount;

  return 0;
 }

 if (m_socket == INVALID_SOCKET)
  return 0;

 byteCount = m_inBuffer->HasData(m_socket);
 if (m_inBuffer->m_err)
 {
  SetError(VPNET_ERR_WSOCK, m_inBuffer->m_err);
  closesocket(m_socket);
  m_socket = INVALID_SOCKET;
 }

 return byteCount;
#else

 if (!ioctlsocket(m_socket, FIONREAD, &byteCount))
  return byteCount;

 return 0;
#endif
}


