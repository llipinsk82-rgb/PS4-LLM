#ifndef GARLIC_MCP_HTTPS_H
#define GARLIC_MCP_HTTPS_H
#include <stddef.h>
typedef struct {
    int http_id;         /* caller-owned initialized SceHttp context */
    const char* host;    /* live: exact mcp.blackserv.eu; probe: DNS name */
    const char* bearer;  /* live: scoped ps4_ token; probe: NULL */
} McpHttps;
/* Credential-free diagnostic trace; no response bodies or secrets. */
typedef struct {
    const char* stage;  /* fixed diagnostic label, not remote input */
    int stage_rc;
    int send_attempted;
    int send_rc;
    int http_status;
    int ssl_query_rc;
    int ssl_error;
    unsigned int ssl_detail;
} McpHttpsTrace;
int mcp_https_probe(const McpHttps* cfg, McpHttpsTrace* trace);
/* Classify a credential-free probe, never authorize a real request. */
int mcp_https_probe_pass(const McpHttpsTrace* trace, unsigned int expected_detail, int auth_gate);
int mcp_https_config_valid(const McpHttps* cfg);
/* Live requests use only /ps4/mcp; never the administrative /mcp. */
int mcp_https_post(void* opaque, const char* request, size_t request_len,
                   char* response, size_t response_capacity,
                   size_t* response_len, int* status_code);
#endif
