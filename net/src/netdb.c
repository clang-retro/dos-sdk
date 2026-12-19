/* netdb.c - names of hosts, services, protocols and networks.
 *
 * A host name is looked up in this order: a numeric address, "localhost",
 * the HOSTS file (in the directory of WATTCP.CFG, else the current
 * directory; lines of "address name alias..."), then DNS (lwIP's
 * resolver, with the servers of the configuration or of DHCP). The
 * services and protocols are built-in lists of the common ones.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "socket-local.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "lwip/dns.h"

int h_errno;

/* ------------------------------------------------------------------ */
/* Services and protocols */

struct svc {
  const char *name;
  unsigned short port;
  unsigned char tcp, udp;
};

static const struct svc services[] = {
    {"echo", 7, 1, 1},       {"discard", 9, 1, 1},   {"daytime", 13, 1, 1},
    {"chargen", 19, 1, 1},   {"ftp-data", 20, 1, 0}, {"ftp", 21, 1, 0},
    {"ssh", 22, 1, 0},       {"telnet", 23, 1, 0},   {"smtp", 25, 1, 0},
    {"time", 37, 1, 1},      {"domain", 53, 1, 1},   {"bootps", 67, 0, 1},
    {"bootpc", 68, 0, 1},    {"tftp", 69, 0, 1},     {"gopher", 70, 1, 0},
    {"finger", 79, 1, 0},    {"http", 80, 1, 0},     {"www", 80, 1, 0},
    {"pop3", 110, 1, 0},     {"sunrpc", 111, 1, 1},  {"ident", 113, 1, 0},
    {"nntp", 119, 1, 0},     {"ntp", 123, 1, 1},     {"netbios-ns", 137, 1, 1},
    {"netbios-dgm", 138, 0, 1}, {"netbios-ssn", 139, 1, 0}, {"imap", 143, 1, 0},
    {"snmp", 161, 0, 1},     {"irc", 194, 1, 0},     {"ldap", 389, 1, 1},
    {"https", 443, 1, 0},    {"syslog", 514, 0, 1},  {"printer", 515, 1, 0},
    {"imaps", 993, 1, 0},    {"pop3s", 995, 1, 0},   {"socks", 1080, 1, 0},
    {"mysql", 3306, 1, 0},   {"http-alt", 8080, 1, 0},
};
#define NSERVICES (sizeof(services) / sizeof(services[0]))

struct proto {
  const char *name;
  const char *alias;
  int number;
};

static const struct proto protocols[] = {
    {"ip", "IP", 0},   {"icmp", "ICMP", 1},   {"tcp", "TCP", 6},
    {"udp", "UDP", 17}, {"ipv6", "IPv6", 41}, {"ipv6-icmp", "IPv6-ICMP", 58},
};
#define NPROTOCOLS (sizeof(protocols) / sizeof(protocols[0]))

static struct servent serv_ent;
static char *serv_aliases[1];
static unsigned serv_pos;

/* Fills serv_ent from entry i and the protocol proto. */
static struct servent *make_serv(unsigned i, const char *proto) {
  serv_ent.s_name = (char *)services[i].name;
  serv_ent.s_aliases = serv_aliases;
  serv_ent.s_port = htons(services[i].port);
  serv_ent.s_proto = (char *)proto;
  return &serv_ent;
}

/* The protocol that entry i has and that proto asks for, or NULL. */
static const char *serv_proto(unsigned i, const char *proto) {
  if (!proto || !strcmp(proto, "tcp")) {
    if (services[i].tcp) return "tcp";
    if (proto) return NULL;
  }
  if ((!proto || !strcmp(proto, "udp")) && services[i].udp) return "udp";
  return NULL;
}

/* Finds a service by name and protocol in the built-in table. */
struct servent *getservbyname(const char *name, const char *proto) {
  for (unsigned i = 0; i < NSERVICES; i++) {
    if (strcmp(services[i].name, name)) continue;
    const char *p = serv_proto(i, proto);
    if (p) return make_serv(i, p);
  }
  return NULL;
}

/* Finds a service by port (network order) and protocol. */
struct servent *getservbyport(int port, const char *proto) {
  unsigned short p = ntohs((unsigned short)port);
  for (unsigned i = 0; i < NSERVICES; i++) {
    if (services[i].port != p) continue;
    const char *pr = serv_proto(i, proto);
    if (pr) return make_serv(i, pr);
  }
  return NULL;
}

/* Starts the service table again from the first entry. */
void setservent(int stayopen) {
  (void)stayopen;
  serv_pos = 0;
}

/* Gives the next entry of the service table, or NULL at the end. */
struct servent *getservent(void) {
  if (serv_pos >= NSERVICES) return NULL;
  unsigned i = serv_pos++;
  return make_serv(i, serv_proto(i, NULL));
}

void endservent(void) { serv_pos = 0; }

static struct protoent proto_ent;
static char *proto_aliases[2];
static unsigned proto_pos;

/* Fills proto_ent from entry i. */
static struct protoent *make_proto(unsigned i) {
  proto_ent.p_name = (char *)protocols[i].name;
  proto_aliases[0] = (char *)protocols[i].alias;
  proto_aliases[1] = NULL;
  proto_ent.p_aliases = proto_aliases;
  proto_ent.p_proto = protocols[i].number;
  return &proto_ent;
}

/* Finds a protocol by name in the built-in table. */
struct protoent *getprotobyname(const char *name) {
  for (unsigned i = 0; i < NPROTOCOLS; i++)
    if (!strcmp(protocols[i].name, name) || !strcmp(protocols[i].alias, name))
      return make_proto(i);
  return NULL;
}

/* Finds a protocol by number in the built-in table. */
struct protoent *getprotobynumber(int proto) {
  for (unsigned i = 0; i < NPROTOCOLS; i++)
    if (protocols[i].number == proto) return make_proto(i);
  return NULL;
}

/* Starts the protocol table again from the first entry. */
void setprotoent(int stayopen) {
  (void)stayopen;
  proto_pos = 0;
}

/* Gives the next entry of the protocol table, or NULL at the end. */
struct protoent *getprotoent(void) {
  return proto_pos < NPROTOCOLS ? make_proto(proto_pos++) : NULL;
}

void endprotoent(void) { proto_pos = 0; }

/* There is no networks file. */
struct netent *getnetbyname(const char *name) {
  (void)name;
  return NULL;
}
/* There is no network database: always gives NULL. */
struct netent *getnetbyaddr(uint32_t net, int type) {
  (void)net;
  (void)type;
  return NULL;
}
struct netent *getnetent(void) { return NULL; }
void setnetent(int stayopen) { (void)stayopen; }
void endnetent(void) {}

/* ------------------------------------------------------------------ */
/* Hosts */

#define MAX_ALIASES 4

static struct hostent host_ent;
static char host_name[256];
static char host_alias_buf[MAX_ALIASES][64];
static char *host_aliases[MAX_ALIASES + 1];
static struct in_addr host_addr4;
#if LWIP_IPV6
static struct in6_addr host_addr6;
#endif
static char *host_addrs[2];
static FILE *hosts_file;
static int hosts_stay;

/* Opens the HOSTS file next to WATTCP.CFG, or in the current directory. */
static FILE *open_hosts(void) {
  const char *env = getenv("WATTCP.CFG");
  if (env && *env) {
    char path[128];
    size_t n = strlen(env);
    /* WATTCP.CFG may name the file: take its directory. */
    const char *slash = strrchr(env, '\\');
    const char *fs = strrchr(env, '/');
    if (fs > slash) slash = fs;
    if (n > 4 && !strcasecmp(env + n - 4, ".CFG") && slash)
      n = (size_t)(slash - env);
    if (n + 8 < sizeof(path)) {
      memcpy(path, env, n);
      path[n] = 0;
      if (n && path[n - 1] != '\\' && path[n - 1] != '/') strcat(path, "\\");
      strcat(path, "HOSTS");
      FILE *f = fopen(path, "r");
      if (f) return f;
    }
  }
  return fopen("HOSTS", "r");
}

/* Sets host_ent to one address and a name, with no aliases. */
static struct hostent *make_host(const char *name, int family, const void *addr) {
  strncpy(host_name, name, sizeof(host_name) - 1);
  host_name[sizeof(host_name) - 1] = 0;
  host_ent.h_name = host_name;
  host_aliases[0] = NULL;
  host_ent.h_aliases = host_aliases;
  host_ent.h_addrtype = family;
#if LWIP_IPV6
  if (family == AF_INET6) {
    memcpy(&host_addr6, addr, 16);
    host_addrs[0] = (char *)&host_addr6;
    host_ent.h_length = 16;
  } else
#endif
  {
    memcpy(&host_addr4, addr, 4);
    host_addrs[0] = (char *)&host_addr4;
    host_ent.h_length = 4;
  }
  host_addrs[1] = NULL;
  host_ent.h_addr_list = host_addrs;
  return &host_ent;
}

/* Reads the next valid line of the open HOSTS file into host_ent. */
static struct hostent *next_hosts_line(void) {
  char line[256];
  while (hosts_file && fgets(line, sizeof(line), hosts_file)) {
    char *c = strchr(line, '#');
    if (c) *c = 0;
    char *save = NULL;
    char *addr = strtok_r(line, " \t\r\n", &save);
    char *name = addr ? strtok_r(NULL, " \t\r\n", &save) : NULL;
    if (!name) continue;
    uint8_t buf[16];
    int family;
    if (inet_pton(AF_INET, addr, buf) == 1)
      family = AF_INET;
#if LWIP_IPV6
    else if (inet_pton(AF_INET6, addr, buf) == 1)
      family = AF_INET6;
#endif
    else
      continue;
    make_host(name, family, buf);
    int n = 0;
    char *alias;
    while (n < MAX_ALIASES && (alias = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
      strncpy(host_alias_buf[n], alias, sizeof(host_alias_buf[n]) - 1);
      host_alias_buf[n][sizeof(host_alias_buf[n]) - 1] = 0;
      host_aliases[n] = host_alias_buf[n];
      n++;
    }
    host_aliases[n] = NULL;
    return &host_ent;
  }
  return NULL;
}

/* Opens the HOSTS file again at its first line. */
void sethostent(int stayopen) {
  if (hosts_file)
    rewind(hosts_file);
  else
    hosts_file = open_hosts();
  hosts_stay = stayopen;
}

/* Gives the next entry of the HOSTS file, or NULL at the end. */
struct hostent *gethostent(void) {
  if (!hosts_file) hosts_file = open_hosts();
  return next_hosts_line();
}

/* Closes the HOSTS file. */
void endhostent(void) {
  if (hosts_file) fclose(hosts_file);
  hosts_file = NULL;
  hosts_stay = 0;
}

/* Finds a name in the HOSTS file, of family (AF_UNSPEC for any). */
static struct hostent *hosts_by_name(const char *name, int family) {
  sethostent(hosts_stay);
  struct hostent *h;
  while ((h = next_hosts_line()) != NULL) {
    if (family != AF_UNSPEC && h->h_addrtype != family) continue;
    if (!strcasecmp(h->h_name, name)) break;
    int match = 0;
    for (char **a = h->h_aliases; *a; a++)
      if (!strcasecmp(*a, name)) match = 1;
    if (match) break;
  }
  if (!hosts_stay) endhostent();
  return h;
}

/* Finds an address in the HOSTS file. */
static struct hostent *hosts_by_addr(const void *addr, int len, int family) {
  sethostent(hosts_stay);
  struct hostent *h;
  while ((h = next_hosts_line()) != NULL)
    if (h->h_addrtype == family && h->h_length == len && !memcmp(h->h_addr_list[0], addr, (size_t)len))
      break;
  if (!hosts_stay) endhostent();
  return h;
}

/* The state of one DNS lookup. */
struct dns_wait {
  int done;
  int found;
  ip_addr_t addr;
};

/* lwIP's resolver has an answer, or none. */
static void dns_cb(const char *name, const ip_addr_t *ip, void *arg) {
  (void)name;
  struct dns_wait *w = arg;
  w->done = 1;
  if (ip) {
    w->found = 1;
    w->addr = *ip;
  }
}

/* Asks DNS for a name, of family (AF_UNSPEC: IPv4, then IPv6). Gives 0
 * and the address, or an h_errno value. */
static int dns_lookup(const char *name, int family, ip_addr_t *out) {
  __dosnet_ensure();
  u8_t type = LWIP_DNS_ADDRTYPE_IPV4;
#if LWIP_IPV6
  if (family == AF_INET6)
    type = LWIP_DNS_ADDRTYPE_IPV6;
  else if (family == AF_UNSPEC)
    type = LWIP_DNS_ADDRTYPE_IPV4_IPV6;
#else
  if (family == AF_INET6) return HOST_NOT_FOUND;
#endif
  struct dns_wait w = {0, 0, IPADDR4_INIT(0)};
  err_t err = dns_gethostbyname_addrtype(name, &w.addr, dns_cb, &w, type);
  if (err == ERR_OK) {
    *out = w.addr;
    return 0;
  }
  if (err != ERR_INPROGRESS) return NO_RECOVERY;
  uint32_t start = sys_now();
  while (!w.done) {
    dosnet_poll();
    if (sys_now() - start > 20000u) return TRY_AGAIN;
    dosnet_idle();
  }
  if (!w.found) return HOST_NOT_FOUND;
  *out = w.addr;
  return 0;
}

/* Looks up a host name of family. Gives host_ent, or NULL with h_errno. */
static struct hostent *lookup(const char *name, int family) {
  if (!name) {
    h_errno = HOST_NOT_FOUND;
    return NULL;
  }
  uint8_t buf[16];
  if ((family == AF_UNSPEC || family == AF_INET) && inet_aton(name, (struct in_addr *)buf))
    return make_host(name, AF_INET, buf);
#if LWIP_IPV6
  if ((family == AF_UNSPEC || family == AF_INET6) && inet_pton(AF_INET6, name, buf) == 1)
    return make_host(name, AF_INET6, buf);
#endif
  if (!strcasecmp(name, "localhost") && family != AF_INET6) {
    uint32_t lo = htonl(INADDR_LOOPBACK);
    return make_host(name, AF_INET, &lo);
  }
  struct hostent *h = hosts_by_name(name, family);
  if (h) return h;
  ip_addr_t ip;
  int e = dns_lookup(name, family, &ip);
  if (e) {
    h_errno = e;
    return NULL;
  }
#if LWIP_IPV6
  if (IP_IS_V6(&ip)) return make_host(name, AF_INET6, ip_2_ip6(&ip)->addr);
#endif
  uint32_t v4 = ip4_addr_get_u32(ip_2_ip4(&ip));
  return make_host(name, AF_INET, &v4);
}

struct hostent *gethostbyname(const char *name) { return lookup(name, AF_INET); }

/* Finds the name of an address in HOSTS; sets h_errno when not found. */
struct hostent *gethostbyaddr(const void *addr, socklen_t len, int type) {
  if ((type != AF_INET || len != 4) && (type != AF_INET6 || len != 16)) {
    h_errno = NO_RECOVERY;
    return NULL;
  }
  if (type == AF_INET && ntohl(*(const uint32_t *)addr) == INADDR_LOOPBACK)
    return make_host("localhost", AF_INET, addr);
  struct hostent *h = hosts_by_addr(addr, (int)len, type);
  if (h) return h;
  /* lwIP has no reverse lookup: give the address as its name. */
  char text[INET6_ADDRSTRLEN];
  inet_ntop(type, addr, text, sizeof(text));
  return make_host(text, type, addr);
}

/* Gives the text of an h_errno value. */
const char *hstrerror(int err) {
  switch (err) {
  case 0: return "Resolver: no error";
  case HOST_NOT_FOUND: return "Unknown host";
  case TRY_AGAIN: return "Host name lookup failure";
  case NO_RECOVERY: return "Unknown server error";
  case NO_DATA: return "No address associated with name";
  default: return "Unknown resolver error";
  }
}

/* Writes S and the text of h_errno to stderr. */
void herror(const char *s) {
  if (s && *s)
    fprintf(stderr, "%s: %s\n", s, hstrerror(h_errno));
  else
    fprintf(stderr, "%s\n", hstrerror(h_errno));
}

/* ------------------------------------------------------------------ */
/* getaddrinfo and getnameinfo */

/* One result: the addrinfo, its address and its name, in one block. */
struct ai_block {
  struct addrinfo ai;
  struct sockaddr_storage ss;
  char name[];
};

/* Makes one result for an address of family. */
static struct addrinfo *make_ai(int family, const void *addr, unsigned short port, int socktype,
                                int protocol, const char *canon) {
  size_t nlen = canon ? strlen(canon) + 1 : 0;
  struct ai_block *b = calloc(1, sizeof(*b) + nlen);
  if (!b) return NULL;
  b->ai.ai_family = family;
  b->ai.ai_socktype = socktype;
  b->ai.ai_protocol = protocol;
  b->ai.ai_addr = (struct sockaddr *)&b->ss;
  if (family == AF_INET6) {
    struct sockaddr_in6 *in6 = (struct sockaddr_in6 *)&b->ss;
    in6->sin6_family = AF_INET6;
    in6->sin6_port = port;
    memcpy(&in6->sin6_addr, addr, 16);
    b->ai.ai_addrlen = sizeof(*in6);
  } else {
    struct sockaddr_in *in = (struct sockaddr_in *)&b->ss;
    in->sin_family = AF_INET;
    in->sin_port = port;
    memcpy(&in->sin_addr, addr, 4);
    b->ai.ai_addrlen = sizeof(*in);
  }
  if (canon) {
    memcpy(b->name, canon, nlen);
    b->ai.ai_canonname = b->name;
  }
  return &b->ai;
}

/* Frees a list that getaddrinfo made. */
void freeaddrinfo(struct addrinfo *ai) {
  while (ai) {
    struct addrinfo *next = ai->ai_next;
    free(ai);
    ai = next;
  }
}

/* The port of a service name or number, in network order. Gives 0 and
 * the port, or EAI_SERVICE. */
static int service_port(const char *service, int socktype, int flags, unsigned short *port) {
  *port = 0;
  if (!service) return 0;
  char *end;
  long v = strtol(service, &end, 10);
  if (*service && !*end) {
    if (v < 0 || v > 65535) return EAI_SERVICE;
    *port = htons((unsigned short)v);
    return 0;
  }
  if (flags & AI_NUMERICSERV) return EAI_NONAME;
  struct servent *se =
      getservbyname(service, socktype == SOCK_DGRAM ? "udp" : socktype == SOCK_STREAM ? "tcp" : NULL);
  if (!se) return EAI_SERVICE;
  *port = (unsigned short)se->s_port;
  return 0;
}

/* Finds the addresses of NODE and SERVICE (HOSTS, then DNS) as a list. */
int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints,
                struct addrinfo **res) {
  int family = hints ? hints->ai_family : AF_UNSPEC;
  int socktype = hints ? hints->ai_socktype : 0;
  int protocol = hints ? hints->ai_protocol : 0;
  int flags = hints ? hints->ai_flags : 0;
  if (!res) return EAI_FAIL;
  *res = NULL;
  if (!node && !service) return EAI_NONAME;
  if (family != AF_UNSPEC && family != AF_INET && family != AF_INET6) return EAI_FAMILY;
#if !LWIP_IPV6
  if (family == AF_INET6) return EAI_FAMILY;
#endif
  if (socktype != 0 && socktype != SOCK_STREAM && socktype != SOCK_DGRAM) return EAI_SOCKTYPE;
  unsigned short port;
  int e = service_port(service, socktype, flags, &port);
  if (e) return e;

  /* The address. */
  uint8_t addr[16];
  int afam;
  const char *canon = NULL;
  if (!node) {
    /* Any address for AI_PASSIVE, else the loopback. */
#if LWIP_IPV6
    afam = family == AF_INET6 ? AF_INET6 : AF_INET;
#else
    afam = AF_INET;
#endif
    memset(addr, 0, sizeof(addr));
    if (!(flags & AI_PASSIVE)) {
      if (afam == AF_INET6)
        addr[15] = 1;
      else
        *(uint32_t *)addr = htonl(INADDR_LOOPBACK);
    }
  } else if ((family != AF_INET6) && inet_pton(AF_INET, node, addr) == 1) {
    afam = AF_INET;
#if LWIP_IPV6
  } else if (family != AF_INET && inet_pton(AF_INET6, node, addr) == 1) {
    afam = AF_INET6;
#endif
  } else if (family != AF_INET6 && inet_aton(node, (struct in_addr *)addr)) {
    afam = AF_INET;
  } else {
    if (flags & AI_NUMERICHOST) return EAI_NONAME;
    struct hostent *h = lookup(node, family);
    if (!h) return h_errno == TRY_AGAIN ? EAI_AGAIN : EAI_NONAME;
    afam = h->h_addrtype;
    memcpy(addr, h->h_addr_list[0], (size_t)h->h_length);
    canon = h->h_name;
  }
  if ((flags & AI_V4MAPPED) && family == AF_INET6 && afam == AF_INET) {
    memmove(addr + 12, addr, 4);
    memset(addr, 0, 10);
    addr[10] = addr[11] = 0xff;
    afam = AF_INET6;
  }
  if (!(flags & AI_CANONNAME)) canon = NULL;
  else if (!canon) canon = node;

  /* One result for each socket type. */
  struct addrinfo *head = NULL, **tail = &head;
  static const int types[] = {SOCK_STREAM, SOCK_DGRAM};
  for (int i = 0; i < 2; i++) {
    if (socktype && socktype != types[i]) continue;
    int proto = types[i] == SOCK_STREAM ? IPPROTO_TCP : IPPROTO_UDP;
    if (protocol && protocol != proto) continue;
    struct addrinfo *ai = make_ai(afam, addr, port, types[i], proto, canon);
    if (!ai) {
      freeaddrinfo(head);
      return EAI_MEMORY;
    }
    canon = NULL; /* the name is only in the first result */
    *tail = ai;
    tail = &ai->ai_next;
  }
  if (!head) return EAI_SOCKTYPE;
  *res = head;
  return 0;
}

/* Gives the host name and the service name of an address. */
int getnameinfo(const struct sockaddr *sa, socklen_t salen, char *host, socklen_t hostlen,
                char *serv, socklen_t servlen, int flags) {
  const void *addr;
  int family = sa ? sa->sa_family : AF_UNSPEC;
  unsigned short port;
  int alen;
  if (family == AF_INET && salen >= sizeof(struct sockaddr_in)) {
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    addr = &in->sin_addr;
    port = in->sin_port;
    alen = 4;
  } else if (family == AF_INET6 && salen >= sizeof(struct sockaddr_in6)) {
    const struct sockaddr_in6 *in6 = (const struct sockaddr_in6 *)sa;
    addr = &in6->sin6_addr;
    port = in6->sin6_port;
    alen = 16;
  } else {
    return EAI_FAMILY;
  }
  if (host && hostlen) {
    const char *name = NULL;
    if (!(flags & NI_NUMERICHOST)) {
      if (family == AF_INET && ntohl(*(const uint32_t *)addr) == INADDR_LOOPBACK) {
        name = "localhost";
      } else {
        struct hostent *h = hosts_by_addr(addr, alen, family);
        if (h) name = h->h_name;
      }
    }
    if (!name && (flags & NI_NAMEREQD)) return EAI_NONAME;
    if (name) {
      if (strlen(name) >= hostlen) return EAI_OVERFLOW;
      strcpy(host, name);
    } else if (!inet_ntop(family, addr, host, hostlen)) {
      return EAI_OVERFLOW;
    }
  }
  if (serv && servlen) {
    struct servent *se = NULL;
    if (!(flags & NI_NUMERICSERV)) se = getservbyport(port, (flags & NI_DGRAM) ? "udp" : "tcp");
    char buf[8];
    const char *s = se ? se->s_name : buf;
    if (!se) snprintf(buf, sizeof(buf), "%u", (unsigned)ntohs(port));
    if (strlen(s) >= servlen) return EAI_OVERFLOW;
    strcpy(serv, s);
  }
  return 0;
}

/* Gives the text of a getaddrinfo error code. */
const char *gai_strerror(int ecode) {
  switch (ecode) {
  case 0: return "Success";
  case EAI_AGAIN: return "Temporary failure in name resolution";
  case EAI_BADFLAGS: return "Bad value for ai_flags";
  case EAI_FAIL: return "Non-recoverable failure in name resolution";
  case EAI_FAMILY: return "ai_family not supported";
  case EAI_MEMORY: return "Memory allocation failure";
  case EAI_NONAME: return "Name or service not known";
  case EAI_SERVICE: return "Servname not supported for ai_socktype";
  case EAI_SOCKTYPE: return "ai_socktype not supported";
  case EAI_SYSTEM: return "System error";
  case EAI_OVERFLOW: return "Argument buffer overflow";
  default: return "Unknown error";
  }
}
