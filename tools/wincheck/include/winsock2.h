#pragma once
#include <windows.h>
typedef UINT_PTR SOCKET; typedef unsigned char u_char; typedef unsigned short u_short; typedef unsigned int u_int; typedef unsigned long u_long;
#define INVALID_SOCKET (SOCKET)(~0)
#define SOCKET_ERROR (-1)
#define FD_SETSIZE 64
typedef struct fd_set { u_int fd_count; SOCKET fd_array[FD_SETSIZE]; } fd_set;
#define FD_ZERO(s) (((fd_set *)(s))->fd_count = 0)
#define FD_SET(f, s) do { ((fd_set *)(s))->fd_array[((fd_set *)(s))->fd_count++] = (f); } while (0)
#define FD_ISSET(f, s) __WSAFDIsSet((SOCKET)(f), (fd_set *)(s))
struct timeval { long tv_sec, tv_usec; };
typedef struct in_addr { union { struct { UCHAR s_b1, s_b2, s_b3, s_b4; } S_un_b; ULONG S_addr; } S_un; } IN_ADDR;
#define s_addr S_un.S_addr
struct sockaddr { USHORT sa_family; CHAR sa_data[14]; }; struct sockaddr_in { SHORT sin_family; USHORT sin_port; IN_ADDR sin_addr; CHAR sin_zero[8]; }; struct sockaddr_storage { SHORT ss_family; CHAR pad[126]; };
struct hostent { char *h_name; char **h_aliases; short h_addrtype, h_length; char **h_addr_list; };
typedef struct { WORD wVersion, wHighVersion; unsigned short iMaxSockets, iMaxUdpDg; char *lpVendorInfo; char szDescription[257], szSystemStatus[129]; } WSADATA, *LPWSADATA;
typedef struct pollfd { SOCKET fd; SHORT events, revents; } WSAPOLLFD, *LPWSAPOLLFD;
#define POLLRDNORM 0x0100
#define POLLRDBAND 0x0200
#define POLLIN (POLLRDNORM | POLLRDBAND)
#define POLLOUT 0x0010
#define POLLERR 1
#define POLLHUP 2
#define POLLNVAL 4
#define AF_UNSPEC 0
#define AF_UNIX 1
#define AF_INET 2
#define AF_INET6 23
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define IPPROTO_TCP 6
#define SOL_SOCKET 0xffff
#define SO_REUSEADDR 4
#define SO_KEEPALIVE 8
#define SO_EXCLUSIVEADDRUSE ((int)(~SO_REUSEADDR))
#define SO_SNDTIMEO 0x1005
#define SO_RCVTIMEO 0x1006
#define SO_ERROR 0x1007
#define TCP_NODELAY 1
#define MSG_PEEK 2
#define SD_RECEIVE 0
#define SD_SEND 1
#define SD_BOTH 2
#define SOMAXCONN 0x7fffffff
#define INADDR_ANY (ULONG)0
#define INADDR_LOOPBACK 0x7f000001
#define INADDR_NONE 0xffffffff
#define FIONBIO 0x8004667e
#define WSAEWOULDBLOCK 10035L
#define WSAEINPROGRESS 10036L
#define WSAETIMEDOUT 10060L
#define WSAECONNRESET 10054L
#define WSAEINTR 10004L
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))
#define S(r) __declspec(dllimport) r WINAPI
S(int) WSAStartup(WORD, LPWSADATA); S(int) WSACleanup(void); S(int) WSAGetLastError(void); S(int) WSAPoll(LPWSAPOLLFD, ULONG, INT); S(SOCKET) socket(int, int, int); S(int) bind(SOCKET, const struct sockaddr *, int); S(int) listen(SOCKET, int); S(SOCKET) accept(SOCKET, struct sockaddr *, int *); S(int) connect(SOCKET, const struct sockaddr *, int); S(int) send(SOCKET, const char *, int, int); S(int) recv(SOCKET, char *, int, int); S(int) shutdown(SOCKET, int); S(int) closesocket(SOCKET); S(int) setsockopt(SOCKET, int, int, const char *, int); S(int) getsockopt(SOCKET, int, int, char *, int *); S(int) getsockname(SOCKET, struct sockaddr *, int *); S(int) getpeername(SOCKET, struct sockaddr *, int *); S(int) ioctlsocket(SOCKET, long, u_long *); S(int) select(int, fd_set *, fd_set *, fd_set *, const struct timeval *); S(int) __WSAFDIsSet(SOCKET, fd_set *); S(int) gethostname(char *, int); S(struct hostent *) gethostbyname(const char *); S(u_short) htons(u_short); S(u_short) ntohs(u_short); S(u_long) htonl(u_long); S(u_long) ntohl(u_long); S(char *) inet_ntoa(IN_ADDR); S(unsigned long) inet_addr(const char *);
#undef S
