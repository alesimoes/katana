#pragma once
#include <winsock2.h>
typedef int socklen_t;
typedef struct in6_addr { union { UCHAR Byte[16]; USHORT Word[8]; } u; } IN6_ADDR;
#define s6_addr u.Byte
struct sockaddr_in6 { USHORT sin6_family, sin6_port; ULONG sin6_flowinfo; IN6_ADDR sin6_addr; ULONG sin6_scope_id; };
struct addrinfo { int ai_flags, ai_family, ai_socktype, ai_protocol; size_t ai_addrlen; char *ai_canonname; struct sockaddr *ai_addr; struct addrinfo *ai_next; };
#define INET_ADDRSTRLEN 22
#define INET6_ADDRSTRLEN 65
#define IPPROTO_IPV6 41
#define IPV6_V6ONLY 27
#define AI_PASSIVE 1
#define AI_NUMERICHOST 4
#define NI_NUMERICHOST 2
#define S(r) __declspec(dllimport) r WINAPI
S(int) getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **); S(void) freeaddrinfo(struct addrinfo *); S(int) getnameinfo(const struct sockaddr *, socklen_t, char *, DWORD, char *, DWORD, int); S(INT) inet_pton(INT, LPCSTR, PVOID); S(PCSTR) inet_ntop(INT, LPCVOID, PSTR, size_t);
#undef S
char *gai_strerrorA(int);
#define gai_strerror gai_strerrorA
