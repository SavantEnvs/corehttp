/*
 * Response path: the server's bytes reach the library through transport->recv and are
 * parsed by llhttp inside HTTPClient_Send -> HTTPClient_ReceiveAndParseHttpResponse.
 * Input: byte 0 = recv chunk size - 1 (how the bytes are split across recv calls),
 *        byte 1 = response option flags (bit 0: do-not-parse-body) and method (bit 1: HEAD),
 *        rest   = the response bytes.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "core_http_client.h"

struct NetworkContext
{
    const uint8_t * pData;
    size_t len;
    size_t pos;
    size_t chunk;
};

static int32_t transportRecv( NetworkContext_t * pCtx, void * pBuffer, size_t bytesToRecv )
{
    size_t n = pCtx->len - pCtx->pos;

    if( n > pCtx->chunk )
    {
        n = pCtx->chunk;
    }

    if( n > bytesToRecv )
    {
        n = bytesToRecv;
    }

    memcpy( pBuffer, pCtx->pData + pCtx->pos, n );
    pCtx->pos += n;
    return ( int32_t ) n;
}

static int32_t transportSend( NetworkContext_t * pCtx, const void * pBuffer, size_t bytesToSend )
{
    ( void ) pCtx;
    ( void ) pBuffer;
    return ( int32_t ) bytesToSend;
}

int LLVMFuzzerTestOneInput( const uint8_t * data, size_t size )
{
    uint8_t reqBuf[ 256 ];
    uint8_t respBuf[ 512 ];
    HTTPRequestHeaders_t reqHeaders;
    HTTPRequestInfo_t reqInfo;
    HTTPResponse_t response;
    NetworkContext_t ctx;
    TransportInterface_t transport;

    if( size < 2U )
    {
        return -1;
    }

    memset( &reqInfo, 0, sizeof( reqInfo ) );
    reqInfo.pMethod = ( data[ 1 ] & 2U ) ? "HEAD" : "GET";
    reqInfo.methodLen = strlen( reqInfo.pMethod );
    reqInfo.pPath = "/index.html";
    reqInfo.pathLen = strlen( reqInfo.pPath );
    reqInfo.pHost = "example.com";
    reqInfo.hostLen = strlen( reqInfo.pHost );
    reqInfo.reqFlags = HTTP_REQUEST_KEEP_ALIVE_FLAG;

    reqHeaders.pBuffer = reqBuf;
    reqHeaders.bufferLen = sizeof( reqBuf );

    if( HTTPClient_InitializeRequestHeaders( &reqHeaders, &reqInfo ) != HTTPSuccess )
    {
        return -1;
    }

    ctx.pData = data + 2;
    ctx.len = size - 2U;
    ctx.pos = 0;
    ctx.chunk = ( size_t ) data[ 0 ] + 1U;

    memset( &transport, 0, sizeof( transport ) );
    transport.recv = transportRecv;
    transport.send = transportSend;
    transport.pNetworkContext = &ctx;

    memset( &response, 0, sizeof( response ) );
    response.pBuffer = respBuf;
    response.bufferLen = sizeof( respBuf );
    response.respOptionFlags = ( data[ 1 ] & 1U ) ? HTTP_RESPONSE_DO_NOT_PARSE_BODY_FLAG : 0U;

    ( void ) HTTPClient_Send( &transport, &reqHeaders, NULL, 0, &response, 0 );
    return 0;
}
