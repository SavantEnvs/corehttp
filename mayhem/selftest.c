/* Known-answer tests for coreHTTP: request serialisation, response parsing, header lookup.
 * Built with normal flags (no sanitizers) by build.sh and run by test.sh. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "core_http_client.h"

struct NetworkContext
{
    const char * pData;
    size_t len;
    size_t pos;
};

static int32_t tRecv( NetworkContext_t * c, void * b, size_t n )
{
    size_t m = c->len - c->pos;

    if( m > n )
    {
        m = n;
    }

    memcpy( b, c->pData + c->pos, m );
    c->pos += m;
    return ( int32_t ) m;
}

static int32_t tSend( NetworkContext_t * c, const void * b, size_t n )
{
    ( void ) c;
    ( void ) b;
    return ( int32_t ) n;
}

static int passed, failed;

static void check( const char * name, int ok )
{
    printf( "%s %s\n", ok ? "PASS" : "FAIL", name );
    ok ? passed++ : failed++;
}

static HTTPStatus_t run( const char * resp, HTTPResponse_t * r, uint8_t * buf, size_t bufLen )
{
    uint8_t rq[ 256 ];
    HTTPRequestHeaders_t h = { rq, sizeof( rq ), 0 };
    HTTPRequestInfo_t i;
    NetworkContext_t c = { resp, strlen( resp ), 0 };
    TransportInterface_t t = { tRecv, tSend, NULL, &c };

    memset( &i, 0, sizeof( i ) );
    i.pMethod = "GET"; i.methodLen = 3; i.pPath = "/"; i.pathLen = 1; i.pHost = "h"; i.hostLen = 1;
    HTTPClient_InitializeRequestHeaders( &h, &i );
    memset( r, 0, sizeof( *r ) );
    r->pBuffer = buf;
    r->bufferLen = bufLen;
    return HTTPClient_Send( &t, &h, NULL, 0, r, 0 );
}

int main( void )
{
    uint8_t rq[ 256 ], buf[ 512 ];
    HTTPRequestHeaders_t h = { rq, sizeof( rq ), 0 };
    HTTPRequestInfo_t i;
    HTTPResponse_t r;
    const char * v;
    size_t vl;

    memset( &i, 0, sizeof( i ) );
    i.pMethod = "GET"; i.methodLen = 3; i.pPath = "/a/b"; i.pathLen = 4; i.pHost = "ex.org"; i.hostLen = 6;
    i.reqFlags = HTTP_REQUEST_KEEP_ALIVE_FLAG;
    check( "init request headers status", HTTPClient_InitializeRequestHeaders( &h, &i ) == HTTPSuccess );
    {
        const char * want = "GET /a/b HTTP/1.1\r\nUser-Agent: mayhem-fuzz\r\nHost: ex.org\r\nConnection: keep-alive\r\n\r\n";
        check( "init request headers bytes", h.headersLen == strlen( want ) && memcmp( rq, want, h.headersLen ) == 0 );
    }
    check( "add header status", HTTPClient_AddHeader( &h, "X-A", 3, "bc", 2 ) == HTTPSuccess );
    check( "add range status", HTTPClient_AddRangeHeader( &h, 0, 1023 ) == HTTPSuccess );
    {
        const char * tail = "X-A: bc\r\nRange: bytes=0-1023\r\n\r\n";
        check( "headers tail bytes", h.headersLen > strlen( tail ) && memcmp( rq + h.headersLen - strlen( tail ), tail, strlen( tail ) ) == 0 );
    }
    {
        uint8_t small[ 20 ];
        HTTPRequestHeaders_t s = { small, sizeof( small ), 0 };
        check( "small buffer insufficient memory", HTTPClient_InitializeRequestHeaders( &s, &i ) == HTTPInsufficientMemory );
    }

    check( "200 response status", run( "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Type: text/plain\r\n\r\nhello", &r, buf, sizeof( buf ) ) == HTTPSuccess );
    check( "200 status code", r.statusCode == 200 );
    check( "content length", r.contentLength == 5 );
    check( "body", r.bodyLen == 5 && memcmp( r.pBody, "hello", 5 ) == 0 );
    check( "header count", r.headerCount == 2 );
    check( "read header ok", HTTPClient_ReadHeader( &r, "content-type", 12, &v, &vl ) == HTTPSuccess && vl == 10 && memcmp( v, "text/plain", 10 ) == 0 );
    { HTTPStatus_t s = HTTPClient_ReadHeader( &r, "X-None", 6, &v, &vl ); check( "read header missing", s == HTTPHeaderNotFound || s == HTTPInvalidResponse ); }

    check( "404 response", run( "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", &r, buf, sizeof( buf ) ) == HTTPSuccess && r.statusCode == 404 && r.bodyLen == 0 );
    check( "chunked body", run( "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n", &r, buf, sizeof( buf ) ) == HTTPSuccess && r.bodyLen == 5 && memcmp( r.pBody, "hello", 5 ) == 0 );
    check( "response buffer too small", run( "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", &r, buf, 20 ) == HTTPInsufficientMemory );
    { HTTPStatus_t s = run( "NOT HTTP AT ALL\r\n\r\n", &r, buf, sizeof( buf ) ); check( "garbage rejected", s == HTTPSecurityAlertInvalidCharacter ); }

    printf( "SELFTEST passed=%d failed=%d\n", passed, failed );
    return failed != 0;
}
