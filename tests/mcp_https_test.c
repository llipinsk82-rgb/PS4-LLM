/* Test policy and cleanup with a fake SceHttp implementation, no network. */
#include "mcp_https.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
static int tls_fail,redirect_stuck,send_fail,read_fail,status_code,sends,deletes,auth_seen,probe_mode;
static size_t read_at;
static const char* payload;
/* Synthetic credential, never a provisioned token. */
#define TEST_TOKEN "ps4_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQ"
static void reset(void) {
    tls_fail=redirect_stuck=send_fail=read_fail=sends=deletes=auth_seen=probe_mode=0;
    status_code=200;read_at=0;payload="{}";
}
int32_t sceHttpCreateTemplate(int32_t id,const char* ua,int32_t version,int32_t proxy) {
    assert(id==1 && ua && version==2 && !proxy);return 10;
}
int32_t sceHttpsEnableOption(int32_t id,uint32_t flags) {
    assert(id==10 && flags==0xbdu);return tls_fail?(int32_t)0x8043506bu:0;
}
int32_t sceHttpSetAutoRedirect(int32_t id,int32_t enable){assert(id==10&&!enable);return 0;}
int32_t sceHttpGetAutoRedirect(int32_t id,int32_t* enable){assert(id==10);*enable=redirect_stuck;return 0;}
int32_t sceHttpSetResolveRetry(int32_t id,int32_t retry){assert(id==10&&retry==1);return 0;}
int32_t sceHttpSetResolveTimeOut(int32_t id,uint32_t n){assert(id==10&&n==3000000);return 0;}
int32_t sceHttpSetConnectTimeOut(int32_t id,uint32_t n){return sceHttpSetResolveTimeOut(id,n);}
int32_t sceHttpSetSendTimeOut(int32_t id,uint32_t n){return sceHttpSetResolveTimeOut(id,n);}
int32_t sceHttpSetRecvTimeOut(int32_t id,uint32_t n){return sceHttpSetResolveTimeOut(id,n);}
int32_t sceHttpCreateConnection(int32_t id,const char* host,const char* scheme,uint16_t port,int32_t keep){
    assert(id==10&&!strcmp(host,probe_mode?"test.example":"mcp.blackserv.eu")&&!strcmp(scheme,"https")&&port==443&&!keep);return 11;
}
int32_t sceHttpCreateRequest(int32_t id,int32_t method,const char* path,uint64_t len){
    assert(id==11&&method==1&&!strcmp(path,probe_mode?"/mcp":"/ps4/mcp")&&(probe_mode?len>2:len==2));return 12;
}
int32_t sceHttpAddRequestHeader(int32_t id,const char* name,const char* value,int32_t mode) {
    assert(id==12&&name&&value&&!mode);
    if(!strcmp(name,"Authorization")){assert(!strcmp(value,"Bearer " TEST_TOKEN));auth_seen++;}
    return 0;
}
int32_t sceHttpSendRequest(int32_t id,const void* body,size_t len){
    assert(id==12&&(probe_mode?(len>2&&strstr(body,"ping")!=NULL):(len==2&&!memcmp(body,"{}",2))));
    sends++;return send_fail?(int32_t)0x80431075u:0;
}
int32_t sceHttpsGetSslError(int32_t id,int32_t* err,uint32_t* detail){
    assert(id==12);*err=(int32_t)0x80435060u;*detail=4;return 0;
}
int32_t sceHttpGetStatusCode(int32_t id,int32_t* status){assert(id==12);*status=status_code;return 0;}
int32_t sceHttpReadData(int32_t id,void* dest,uint32_t cap){
    assert(id==12&&cap);if(read_fail)return -1;
    size_t n=strlen(payload)-read_at;if(n>cap)n=cap;
    memcpy(dest,payload+read_at,n);read_at+=n;return (int32_t)n;
}
int32_t sceHttpDeleteRequest(int32_t id){assert(id==12);deletes++;return 0;}
int32_t sceHttpDeleteConnection(int32_t id){assert(id==11);deletes++;return 0;}
int32_t sceHttpDeleteTemplate(int32_t id){assert(id==10);deletes++;return 0;}
int main(void){
    McpHttps cfg={1,"mcp.blackserv.eu",TEST_TOKEN};
    char output[8];size_t n;int status;
    assert(mcp_https_config_valid(&cfg));
    const char* invalid[]={"http://test.example","test.example:443","test.example/mcp","test.example@evil.com","test..example","-test.example","test-.example","127.0.0.1","test.example\n"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);i++){
        cfg.host=invalid[i];assert(!mcp_https_config_valid(&cfg));
    }
    cfg.host="mcp.blackserv.eu";
    cfg.bearer="token\r\nX-Fake: 1";assert(!mcp_https_config_valid(&cfg));
    cfg.bearer=TEST_TOKEN;
    cfg.host="test.example";
    reset();assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));
    assert(!sends&&!auth_seen&&!n&&!status);
    cfg.host="mcp.blackserv.eu";
    cfg.bearer="ordinary-oauth-token";
    reset();assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));
    assert(!sends&&!auth_seen);
    cfg.bearer=NULL;
    reset();assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));
    assert(!sends&&!auth_seen);
    cfg.bearer=TEST_TOKEN;
    reset();assert(!mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(n==2&&status==200&&auth_seen==1&&sends==1&&deletes==3);
    reset();tls_fail=1;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(!sends&&deletes==1&&!n&&!status);
    reset();redirect_stuck=1;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(!sends&&deletes==1);
    reset();status_code=302;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(sends==1&&deletes==3);
    reset();send_fail=1;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(deletes==3);
    reset();read_fail=1;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(deletes==3);
    reset();payload="123456789";assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(!n&&!status&&deletes==3);
    reset();payload="12345678";assert(!mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(n==8&&deletes==3);
    reset();status_code=202;payload="";assert(!mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(!n&&status==202&&deletes==3);
    reset();status_code=202;assert(mcp_https_post(&cfg,"{}",2,output,sizeof(output),&n,&status));assert(!n&&!status&&deletes==3);
    McpHttpsTrace tr;
    reset();assert(mcp_https_probe(&cfg,&tr));assert(!sends&&!tr.send_attempted);
    cfg.bearer=NULL;cfg.host="test.example";
    reset();probe_mode=1;status_code=401;assert(mcp_https_probe(&cfg,&tr));
    assert(tr.http_status==401&&tr.send_attempted&&!tr.send_rc&&!auth_seen&&deletes==3);
    reset();probe_mode=1;send_fail=1;assert(mcp_https_probe(&cfg,&tr));
    assert(tr.send_attempted&&tr.send_rc<0&&!tr.http_status&&tr.ssl_query_rc==0&&
           (uint32_t)tr.ssl_error==0x80435060u&&tr.ssl_detail==4&&!auth_seen&&deletes==3);
    reset();probe_mode=1;tls_fail=1;assert(mcp_https_probe(&cfg,&tr));
    assert(!tr.send_attempted&&!tr.http_status&&tr.ssl_query_rc==-1&&!sends&&deletes==1);
    assert(!strcmp(tr.stage,"tls_flags")&&(uint32_t)tr.stage_rc==0x8043506bu);
    reset();probe_mode=1;redirect_stuck=1;assert(mcp_https_probe(&cfg,&tr));
    assert(!strcmp(tr.stage,"redirect_verify")&&tr.stage_rc==-1&&!sends&&deletes==1);
    /* Exact traces captured on the physical PS4 with FW 10.01. */
    const struct { uint32_t code, detail; } observed[]={
        {0x8095F00Bu,0x04u},{0x8095F00Du,0x08u},{0x8095F00Cu,0x20u}
    };
    McpHttpsTrace positive={.send_attempted=1,.send_rc=0,.http_status=404};
    assert(mcp_https_probe_pass(&positive,0,0));
    assert(!mcp_https_probe_pass(&positive,0,1));
    positive.http_status=401;
    assert(mcp_https_probe_pass(&positive,0,1));
    positive.http_status=200;
    assert(!mcp_https_probe_pass(&positive,0,1));
    for(size_t i=0;i<sizeof(observed)/sizeof(observed[0]);i++){
        uint32_t detail=observed[i].detail;
        McpHttpsTrace t={.send_attempted=1,.send_rc=(int32_t)observed[i].code,
                         .ssl_query_rc=0,.ssl_error=(int32_t)0x8095F00Au,.ssl_detail=detail};
        assert(mcp_https_probe_pass(&t,detail,0));
        assert(!mcp_https_probe_pass(&t,detail==4?8:4,0));
        t.http_status=200;assert(!mcp_https_probe_pass(&t,detail,0));t.http_status=0;
        t.ssl_query_rc=-1;assert(!mcp_https_probe_pass(&t,detail,0));t.ssl_query_rc=0;
        t.ssl_error=0;assert(!mcp_https_probe_pass(&t,detail,0));t.ssl_error=(int32_t)0x8095F00Au;
        t.send_rc=(int32_t)0x80431068u;assert(!mcp_https_probe_pass(&t,detail,0));
        t.send_rc=(int32_t)0x80431075u;t.ssl_error=(int32_t)0x80435060u;
        assert(mcp_https_probe_pass(&t,detail,0));
        t.send_attempted=0;assert(!mcp_https_probe_pass(&t,detail,0));
    }
    puts("Physical TLS trace classification: 5/5 PASS; negative controls PASS");
    puts("MCP HTTPS policy and cleanup: PASS (mock SceHttp only)");return 0;
}
