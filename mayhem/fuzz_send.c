/*
 * Request sending: HTTPClient_Send with a fuzzed body and flags, where the transport's send
 * returns fuzz-chosen lengths (partial writes, zero, negative; never more than requested, per the transport contract) and recv answers with
 * a fixed valid response. The clock is a deterministic counter, not wall time.
 * Input: byte 0 = send flags, byte 1 = request body length (clamped to the rest), then a
 * plan of send return values (one signed byte each, scaled), then the body.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "core_http_client.h"

struct NetworkContext
{
    const int8_t * pPlan;
    size_t planLen;
    size_t planPos;
    size_t recvPos;
};

static uint32_t clockTicks;

static uint32_t fakeClock( void )
{
    return clockTicks++;
}

static const char reply[] = "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nbody";

static int32_t transportRecv( NetworkContext_t * pCtx, void * pBuffer, size_t bytesToRecv )
{
    size_t n = sizeof( reply ) - 1U - pCtx->recvPos;

    if( n > bytesToRecv )
    {
        n = bytesToRecv;
    }

    memcpy( pBuffer, reply + pCtx->recvPos, n );
    pCtx->recvPos += n;
    return ( int32_t ) n;
}

static int32_t transportSend( NetworkContext_t * pCtx, const void * pBuffer, size_t bytesToSend )
{
    int32_t ret;

    ( void ) pBuffer;

    if( pCtx->planPos >= pCtx->planLen )
    {
        return ( int32_t ) bytesToSend;
    }

    ret = ( int32_t ) pCtx->pPlan[ pCtx->planPos++ ];

    if( ret == 127 )
    {
        return ( int32_t ) bytesToSend;
    }

    /* Transport contract: send never reports more bytes than it was asked to send. */
    if( ( ret > 0 ) && ( ( size_t ) ret > bytesToSend ) )
    {
        ret = ( int32_t ) bytesToSend;
    }

    return ret;
}

int LLVMFuzzerTestOneInput( const uint8_t * data, size_t size )
{
    uint8_t reqBuf[ 256 ];
    uint8_t respBuf[ 256 ];
    HTTPRequestHeaders_t reqHeaders;
    HTTPRequestInfo_t reqInfo;
    HTTPResponse_t response;
    NetworkContext_t ctx;
    TransportInterface_t transport;
    size_t bodyLen, planLen;
    uint32_t flags;

    if( size < 2U )
    {
        return -1;
    }

    flags = data[ 0 ] & HTTP_SEND_DISABLE_CONTENT_LENGTH_FLAG;
    bodyLen = data[ 1 ];
    data += 2;
    size -= 2U;
    planLen = size;

    if( bodyLen > size )
    {
        bodyLen = size;
    }

    planLen = size - bodyLen;

    memset( &reqInfo, 0, sizeof( reqInfo ) );
    reqInfo.pMethod = "POST";
    reqInfo.methodLen = 4;
    reqInfo.pPath = "/upload";
    reqInfo.pathLen = 7;
    reqInfo.pHost = "example.com";
    reqInfo.hostLen = 11;
    reqHeaders.pBuffer = reqBuf;
    reqHeaders.bufferLen = sizeof( reqBuf );

    if( HTTPClient_InitializeRequestHeaders( &reqHeaders, &reqInfo ) != HTTPSuccess )
    {
        return -1;
    }

    ctx.pPlan = ( const int8_t * ) data;
    ctx.planLen = planLen;
    ctx.planPos = 0;
    ctx.recvPos = 0;
    clockTicks = 0;

    memset( &transport, 0, sizeof( transport ) );
    transport.recv = transportRecv;
    transport.send = transportSend;
    transport.pNetworkContext = &ctx;

    memset( &response, 0, sizeof( response ) );
    response.pBuffer = respBuf;
    response.bufferLen = sizeof( respBuf );
    response.getTime = fakeClock;

    ( void ) HTTPClient_Send( &transport, &reqHeaders, data + planLen, bodyLen, &response, flags );
    return 0;
}
