#pragma once
/* The network task exclusively owns the raw lwIP API, timers and packet queues. */
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_NETCONN 0
#define LWIP_SOCKET 0
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_DHCP 1
#define LWIP_DNS 0
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE (14 * 1024)
#define PBUF_POOL_SIZE 5
#define PBUF_POOL_BUFSIZE 1536
#define LWIP_STATS 0

#define TCP_MSS 536
#define TCP_SND_BUF 2144
#define TCP_WND 2144
#define MEMP_NUM_SYS_TIMEOUT 12
#define MQTT_OUTPUT_RINGBUF_SIZE 2048
#define MQTT_VAR_HEADER_BUFFER_LEN 256
#define MQTT_REQ_MAX_IN_FLIGHT 8
