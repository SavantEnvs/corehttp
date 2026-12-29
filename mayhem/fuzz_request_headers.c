/*
 * Request-header serialisation: HTTPClient_InitializeRequestHeaders, HTTPClient_AddHeader and
 * HTTPClient_AddRangeHeader into a small fixed buffer.
 * Input: bytes 0-1 = buffer size, 2-9 = range start/end, 10 = flags, 11..14 = lengths of
 * method, path, host and header field; the rest holds those strings back to back, then the value.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "core_http_client.h"

int LLVMFuzzerTestOneInput( const uint8_t * data, size_t size )
{
    uint8_t buf[ 300 ];
    HTTPRequestHeaders_t hdrs;
    HTTPRequestInfo_t info;
    size_t methodLen, pathLen, hostLen, fieldLen, off, bufSize;
    int32_t rangeStart, rangeEnd;
    const char * p;

    if( size < 15U )
    {
        return -1;
    }

    bufSize = ( ( size_t ) data[ 0 ] | ( ( size_t ) data[ 1 ] << 8 ) ) % ( sizeof( buf ) + 1U );
    memcpy( &rangeStart, data + 2, 4 );
    memcpy( &rangeEnd, data + 6, 4 );
    methodLen = data[ 11 ];
    pathLen = data[ 12 ];
    hostLen = data[ 13 ];
    fieldLen = data[ 14 ];
    off = 15U;

    if( ( methodLen + pathLen + hostLen + fieldLen ) > ( size - off ) )
    {
        return -1;
    }

    p = ( const char * ) data + off;
    memset( &info, 0, sizeof( info ) );
    info.pMethod = p;
    info.methodLen = methodLen;
    info.pPath = p + methodLen;
    info.pathLen = pathLen;
    info.pHost = p + methodLen + pathLen;
    info.hostLen = hostLen;
    info.reqFlags = data[ 10 ] & ( HTTP_REQUEST_KEEP_ALIVE_FLAG | HTTP_REQUEST_NO_USER_AGENT_FLAG );

    hdrs.pBuffer = buf;
    hdrs.bufferLen = bufSize;

    if( HTTPClient_InitializeRequestHeaders( &hdrs, &info ) == HTTPSuccess )
    {
        const char * pField = p + methodLen + pathLen + hostLen;
        const char * pValue = pField + fieldLen;
        size_t valueLen = size - off - methodLen - pathLen - hostLen - fieldLen;

        ( void ) HTTPClient_AddHeader( &hdrs, pField, fieldLen, pValue, valueLen );
        ( void ) HTTPClient_AddRangeHeader( &hdrs, rangeStart, rangeEnd );
    }

    return 0;
}
