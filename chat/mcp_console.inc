/* Experimental on-console diagnostic, no network or external credentials.
 * Included only in the separate --mcp-experimental package.
 * Uses the same GPU engine through a local ApiJob, not the LAN HTTP server.
 */
#include "mcp_agent.h"

static int mcp_console_generate(void* ctx,const char* request,size_t len,Sb* result) {
    (void)ctx;
    ApiJob local={0};
    local.fd=-1;
    local.body=(char*)request;
    local.body_len=len;
    api_job_impl(&local,result);
    return result->oom||!result->n ? -1 : 0;
}
static int mcp_console_cancel(void* ctx) {
    (void)ctx;
    return (read_buttons()&ORBIS_PAD_BUTTON_CIRCLE)!=0;
}
static int mcp_console_mock(void* ctx,const char* request,size_t len,
                            char* response,size_t cap,size_t* out_len,int* status) {
    (void)ctx;
    JNode nodes[128];
    int root=json_parse(request,len,nodes,128);
    if(root<0)return -1;
    int method=json_get(nodes,root,"method");
    int idnode=json_get(nodes,root,"id");
    if(method<0||nodes[method].type!=J_STR)return -1;
    Sb m;sb_init(&m);json_str_sb(nodes,method,&m);
    if(!m.p||m.oom){sb_free(&m);return -1;}
    int rc=-1;
    char out[256];
    int n=-1;
    *out_len=0;*status=0;
    if(!strcmp(m.p,"notifications/initialized")&&idnode<0){
        *status=202;rc=0;goto done;
    }
    if(idnode<0||nodes[idnode].type!=J_NUM||nodes[idnode].num<1||nodes[idnode].num>100)goto done;
    int id=(int)nodes[idnode].num;
    if(!strcmp(m.p,"initialize")){
        n=snprintf(out,sizeof(out),"{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"protocolVersion\":\"2025-06-18\"}}",id);
    }else if(!strcmp(m.p,"tools/list")){
        n=snprintf(out,sizeof(out),"{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"tools\":[{\"name\":\"hosts_list\"}]}}",id);
    }else if(!strcmp(m.p,"tools/call")){
        int params=json_get(nodes,root,"params");
        if(params<0||nodes[params].type!=J_OBJ)goto done;
        int name=json_get(nodes,params,"name"),args=json_get(nodes,params,"arguments");
        if(name<0||nodes[name].type!=J_STR||nodes[name].slen!=10||memcmp(nodes[name].s,"hosts_list",10)||
           args<0||nodes[args].type!=J_OBJ||nodes[args].count)goto done;
        n=snprintf(out,sizeof(out),"{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"structuredContent\":{\"host_id\":\"mock-ps4\"}}}",id);
    }
    if(n<0||(size_t)n>=sizeof(out)||(size_t)n>cap)goto done;
    memcpy(response,out,(size_t)n);*out_len=(size_t)n;*status=200;rc=0;
done:
    sb_free(&m);return rc;
}
static void mcp_console_test(void) {
    McpClient client;
    Sb answer;sb_init(&answer);
    int opened=mcp_client_open(&client,mcp_console_mock,NULL)==0;
    int ok=opened && mcp_agent_run(&client,
        "Use sentinel_hosts_list to list allowed hosts. Reply with the returned host_id only.",
        mcp_console_generate,mcp_console_cancel,NULL,&answer)==0 &&
        client.calls_this_turn==1 && answer.p && strstr(answer.p,"mock-ps4");
    msgs_clear();
    const char* label=ok?"MCP diagnostic PASS (local mock, no network)":"MCP diagnostic FAIL or cancelled";
    Msg* note=msg_new(MSG_NOTE);
    msg_append(note,label,strlen(label));
    if(ok){
        Msg* result=msg_new(MSG_NOTE);
        msg_append(result,answer.p,answer.n);
    }
    say("mcp diagnostic %s; tool calls=%u",ok?"PASS":"FAIL",opened?client.calls_this_turn:0);
    sb_free(&answer);
    mcp_client_reset(&client);
    pos=0;need_close=0;hist_n=hist_done=0;api_snap_n=0;
}

#ifdef GARLIC_MCP_TLS_PROBE
#include <orbis/Net.h>
#include <orbis/Http.h>
#define sceSslTerm oo_incomplete_ssl_term
#include <orbis/Ssl.h>
#undef sceSslTerm
extern int32_t sceSslTerm(int32_t);
#include "mcp_https.h"

/* No credentials. Only the probe-owned pools are destroyed.
 * Network initialization is shared with the inbound API.
 * A generic timeout must not count as certificate rejection. */
static void mcp_console_tls_test(void) {
    int pool=-1, ssl=-1, http=-1, rc=-1, passes=0;
    int cleanup_ok=1;
    if (api_prepare_network()<0) { say("mcp tls: net init FAIL"); goto done; }
    rc=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
    if (rc<0) { say("mcp tls: ssl module 0x%08X",(unsigned)rc); goto done; }
    rc=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
    if (rc<0) { say("mcp tls: http module 0x%08X",(unsigned)rc); goto done; }
    pool=sceNetPoolCreate("mcp_tls_test",16*1024,0);
    if(pool<0){say("mcp tls: net pool 0x%08X",(unsigned)pool);goto done;}
    ssl=sceSslInit(512*1024);
    if(ssl<0){say("mcp tls: ssl init 0x%08X",(unsigned)ssl);goto done;}
    http=sceHttpInit(pool,ssl,1024*1024);
    if(http<0){say("mcp tls: http init 0x%08X",(unsigned)http);goto done;}
    static const struct { const char* host; unsigned int expected_detail; int auth_gate; } cases[]={
        {"badssl.com",0,0},
        {"mcp.blackserv.eu",0,1},
        {"wrong.host.badssl.com",0x04,0},
        {"expired.badssl.com",0x08,0},
        {"self-signed.badssl.com",0x20,0},
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(cases[0]);i++){
        if(mcp_console_cancel(NULL)){say("mcp tls: cancelled");break;}
        McpHttps cfg={http,cases[i].host,NULL};
        McpHttpsTrace t;
        int ret=mcp_https_probe(&cfg,&t);
        int ok=0;
        if(cases[i].expected_detail){
            ok=t.send_attempted && t.send_rc<0 && !t.http_status &&
                ((unsigned)t.ssl_error==0x80435060u || (unsigned)t.send_rc==0x80435060u) &&
                t.ssl_query_rc>=0 && (t.ssl_detail&cases[i].expected_detail)!=0;
        }else if(cases[i].auth_gate){
            ok=t.send_attempted && t.send_rc>=0 &&
                (t.http_status==401||t.http_status==403||t.http_status==302);
        }else{
            ok=t.send_attempted && t.send_rc>=0 && t.http_status>=100 && t.http_status<=599;
        }
        passes+=ok;
        say("mcp tls %s %s; rc=%d stage=%s stage_rc=0x%08X send=%d/0x%08X http=%d ssl_query=%d ssl_error=0x%08X detail=0x%08X",
            cases[i].host,ok?"PASS":"FAIL/UNVERIFIED",ret,t.stage?t.stage:"unknown",(unsigned)t.stage_rc,t.send_attempted,(unsigned)t.send_rc,
            t.http_status,t.ssl_query_rc,(unsigned)t.ssl_error,t.ssl_detail);
    }
done:
    if(http>=0 && sceHttpTerm(http)<0) cleanup_ok=0;
    if(ssl>=0 && sceSslTerm(ssl)<0) cleanup_ok=0;
    if(pool>=0) sceNetPoolDestroy(pool);
    int ok=passes==5 && cleanup_ok;
    say("mcp tls diagnostic %s; cases=%d/5 cleanup=%d",ok?"PASS":"FAIL/UNVERIFIED",passes,cleanup_ok);
    msgs_clear();
    Msg* note=msg_new(MSG_NOTE);
    const char* label=ok?"TLS diagnostic PASS (no credentials)":"TLS diagnostic FAIL/UNVERIFIED; inspect log";
    msg_append(note,label,strlen(label));
    pos=0;need_close=0;hist_n=hist_done=0;api_snap_n=0;
}
#endif
