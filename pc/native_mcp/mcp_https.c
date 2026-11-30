/* Experimental PS4 HTTPS transport for stateless MCP. Not activated in Garlic.
 * Caller owns an initialized SceHttp context and the owner-approved endpoint.
 * No secrets embedded; do not expose endpoint or credentials to model tools.
 */
#include "mcp_https.h"
#include "mcp_wire.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
/* OpenOrbis Http.h has incomplete declarations for these three functions.
 * Signatures and SSL flags cross-checked against shadPS4 network/http.h
 * blob 82d692af981f5fa89a29fdd73c3512bae66182d6.
 */
#define sceHttpSetAutoRedirect oo_incomplete_redirect
#define sceHttpSetRecvTimeOut oo_incomplete_recv
#define sceHttpSetResolveRetry oo_incomplete_retry
#define sceHttpsGetSslError oo_incomplete_ssl_error
#include <orbis/Http.h>
#undef sceHttpSetAutoRedirect
#undef sceHttpSetRecvTimeOut
#undef sceHttpSetResolveRetry
#undef sceHttpsGetSslError
extern int32_t sceHttpSetAutoRedirect(int32_t, int32_t);
extern int32_t sceHttpSetRecvTimeOut(int32_t, uint32_t);
extern int32_t sceHttpSetResolveRetry(int32_t, int32_t);
extern int32_t sceHttpsGetSslError(int32_t, int32_t*, uint32_t*);

#define TLS_REQUIRED (0x01u|0x04u|0x08u|0x10u|0x20u|0x80u)
#define IO_TIMEOUT_US 3000000u
#define TOTAL_TIMEOUT_S 15

int mcp_https_config_valid(const McpHttps* cfg) {
    if (!cfg || cfg->http_id < 0 || !cfg->host) return 0;
    size_t n = strnlen(cfg->host, 254);
    if (!n || n > 253 || cfg->host[0] == '.' || cfg->host[n-1] == '.') return 0;
    size_t label = 0;
    int dots = 0, alpha = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = cfg->host[i];
        if (c == '.') {
            if (!label || cfg->host[i-1] == '-') return 0;
            label = 0; dots++; continue;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) alpha = 1;
        else if (!(c >= '0' && c <= '9') && c != '-') return 0;
        if (!label && c == '-') return 0;
        if (++label > 63) return 0;
    }
    if (!dots || !alpha || cfg->host[n-1] == '-') return 0;
    if (cfg->bearer) {
        /* Never send a scoped credential to a caller-selected host. */
        if (strcmp(cfg->host, "mcp.blackserv.eu")) return 0;
        n = strnlen(cfg->bearer, 4097);
        if (n != 47 || memcmp(cfg->bearer, "ps4_", 4)) return 0;
        for (size_t i = 4; i < n; i++) {
            unsigned char c = cfg->bearer[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_')) return 0;
        }
    }
    return 1;
}

static int within(const struct timespec* start) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
    return now.tv_sec - start->tv_sec < TOTAL_TIMEOUT_S;
}
static void wipe(char* p, size_t n) {
    volatile char* v = p;
    while (n--) *v++ = 0;
}

static int post_impl(void* opaque, const char* body, size_t len,
                     char* response, size_t cap, size_t* out_len, int* status,
                     McpHttpsTrace* trace) {
    const McpHttps* cfg = opaque;
    if (!out_len || !status) return -1;
    *out_len = 0; *status = 0;
    if (trace) trace->stage = "validate";
    if (!mcp_https_config_valid(cfg) || !body || !len ||
        len > MCP_WIRE_MAX_ARGUMENTS + 1024u || !response || !cap ||
        cap > MCP_WIRE_MAX_RX) return -1;
    struct timespec start;
    if (trace) trace->stage = "clock_start";
    if (clock_gettime(CLOCK_MONOTONIC, &start)) return -1;
    int tmpl = -1, conn = -1, req = -1, rc = -1, redirect = -1;
    int32_t code = 0;
    char auth[4104];
    size_t n = 0;
    /* Trace every pre-send operation and retain the real SDK error. */
#define CHECK_STAGE(label, expr) do { \
    int step_rc = (expr); \
    if (trace) { trace->stage = (label); trace->stage_rc = step_rc; } \
    if (step_rc < 0) goto done; \
} while (0)
    CHECK_STAGE("create_template", tmpl = sceHttpCreateTemplate(cfg->http_id, "BlackServCoder/0.1", ORBIS_HTTP_VERSION_1_1, 0));
    CHECK_STAGE("tls_flags", sceHttpsEnableOption(tmpl, TLS_REQUIRED));
    CHECK_STAGE("redirect_disable", sceHttpSetAutoRedirect(tmpl, 0));
    CHECK_STAGE("redirect_readback", sceHttpGetAutoRedirect(tmpl, &redirect));
    CHECK_STAGE("redirect_verify", redirect == 0 ? 0 : -1);
    /* Physical PS4 FW 10.01 rejects zero with 0x804311FE.
     * Use one bounded DNS retry; no request/redirect replay. */
    CHECK_STAGE("resolve_retry", sceHttpSetResolveRetry(tmpl, 1));
    CHECK_STAGE("resolve_timeout", sceHttpSetResolveTimeOut(tmpl, IO_TIMEOUT_US));
    CHECK_STAGE("connect_timeout", sceHttpSetConnectTimeOut(tmpl, IO_TIMEOUT_US));
    CHECK_STAGE("send_timeout", sceHttpSetSendTimeOut(tmpl, IO_TIMEOUT_US));
    CHECK_STAGE("recv_timeout", sceHttpSetRecvTimeOut(tmpl, IO_TIMEOUT_US));
    CHECK_STAGE("create_connection", conn = sceHttpCreateConnection(tmpl, cfg->host, "https", 443, 0));
    CHECK_STAGE("deadline_connection", within(&start) ? 0 : -1);
    /* The credential-free certificate probe retains its original path.
     * Authenticated traffic never reaches the admin MCP route. */
    CHECK_STAGE("create_request", req = sceHttpCreateRequest(conn, ORBIS_METHOD_POST,
                    cfg->bearer ? "/ps4/mcp" : "/mcp", len));
    CHECK_STAGE("header_content_type", sceHttpAddRequestHeader(req, "Content-Type", "application/json", 0));
    CHECK_STAGE("header_accept", sceHttpAddRequestHeader(req, "Accept", "application/json, text/event-stream", 0));
    CHECK_STAGE("header_protocol", sceHttpAddRequestHeader(req, "MCP-Protocol-Version", MCP_WIRE_PROTOCOL, 0));
    if (cfg->bearer) {
        int k = snprintf(auth, sizeof(auth), "Bearer %s", cfg->bearer);
        if (k < 0 || (size_t)k >= sizeof(auth) ||
            sceHttpAddRequestHeader(req, "Authorization", auth, 0) < 0) goto done;
    }
    CHECK_STAGE("deadline_send", within(&start) ? 0 : -1);
    int32_t send_rc = sceHttpSendRequest(req, body, len);
    if (trace) { trace->stage = "send_request"; trace->stage_rc = send_rc; }
    if (trace) {
        trace->send_attempted = 1;
        trace->send_rc = send_rc;
        if (send_rc < 0) {
            int32_t ssl_error = 0;
            uint32_t detail = 0;
            trace->ssl_query_rc = sceHttpsGetSslError(req, &ssl_error, &detail);
            trace->ssl_error = ssl_error;
            trace->ssl_detail = detail;
        }
    }
    if (send_rc < 0) goto done;
    CHECK_STAGE("status_code", sceHttpGetStatusCode(req, &code));
    CHECK_STAGE("deadline_status", within(&start) ? 0 : -1);
    if (trace) trace->http_status = code;
#undef CHECK_STAGE
    /* No redirects, auth challenges, or other statuses are followed. */
    if (code != 200 && code != 202) goto done;
    for (;;) {
        if (!within(&start)) goto done;
        char extra;
        uint32_t room = n == cap ? 1u : (uint32_t)(cap - n);
        int got = sceHttpReadData(req, n == cap ? &extra : response+n, room);
        if (got < 0 || (uint32_t)got > room || (n == cap && got)) goto done;
        if (!got) break;
        n += (size_t)got;
    }
    if (!within(&start) || (code == 202 && n)) goto done;
    *out_len = n; *status = code; rc = 0;
done:
    if (req >= 0) sceHttpDeleteRequest(req);
    if (conn >= 0) sceHttpDeleteConnection(conn);
    if (tmpl >= 0) sceHttpDeleteTemplate(tmpl);
    wipe(auth, sizeof(auth));
    return rc;
}

int mcp_https_post(void* opaque, const char* body, size_t len,
                   char* response, size_t cap, size_t* out_len, int* status) {
    const McpHttps* cfg = opaque;
    if (!cfg || !cfg->bearer) {
        if (out_len) *out_len = 0;
        if (status) *status = 0;
        return -1;
    }
    return post_impl(opaque, body, len, response, cap, out_len, status, NULL);
}

int mcp_https_probe(const McpHttps* cfg, McpHttpsTrace* trace) {
    if (!trace) return -1;
    memset(trace, 0, sizeof(*trace));
    trace->ssl_query_rc = -1;
    trace->stage = "probe_validate";
    trace->stage_rc = -1;
    if (!cfg || cfg->bearer) return -1;
    /* Read-only ping, no authentication, no model data. */
    static const char body[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}";
    char response[1024];
    size_t n = 0;
    int status = 0;
    return post_impl((void*)cfg, body, sizeof(body)-1, response,
                     sizeof(response), &n, &status, trace);
}

/* PS4 firmware 10.01 returns native SSL errors as well as the generic HTTPS
 * certificate error represented in the host mock. Require both a matching
 * error and matching certificate detail, with no HTTP response.
 * Native error mapping: https://www.psdevwiki.com/ps4/CE */
int mcp_https_probe_pass(const McpHttpsTrace* t, unsigned int expected_detail, int auth_gate) {
    if (!t || !t->send_attempted) return 0;
    if (expected_detail) {
        uint32_t specific;
        switch (expected_detail) {
            case 0x04u: specific = 0x8095F00Bu; break;
            case 0x08u: specific = 0x8095F00Du; break;
            case 0x20u: specific = 0x8095F00Cu; break;
            default: return 0;
        }
        const uint32_t send = (uint32_t)t->send_rc, ssl = (uint32_t)t->ssl_error;
        const int native = send == specific && ssl == 0x8095F00Au;
        const int generic = (ssl == 0x80435060u || send == 0x80435060u);
        return t->send_rc < 0 && !t->http_status && t->ssl_query_rc >= 0 &&
               (t->ssl_detail & expected_detail) != 0 && (native || generic);
    }
    if (t->send_rc < 0) return 0;
    if (auth_gate) return t->http_status == 401 || t->http_status == 403 || t->http_status == 302;
    return t->http_status >= 100 && t->http_status <= 599;
}
