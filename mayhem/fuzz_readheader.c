/*
 * HTTPClient_ReadHeader: header lookup over a raw response (llhttp parses it).
 * The library searches pResponse->pBuffer/bufferLen (the whole received response, status line
 * included), not pHeaders, so the fuzz bytes are delivered as the response buffer.
 * Input: byte 0 = length of the header name to look up, then the name, then the response bytes.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "core_http_client.h"

int LLVMFuzzerTestOneInput( const uint8_t * data, size_t size )
{
    HTTPResponse_t response;
    const char * pValue = NULL;
    size_t valueLen = 0;
    size_t fieldLen;

    if( size < 1U )
    {
        return -1;
    }

    fieldLen = data[ 0 ];

    if( fieldLen > size - 1U )
    {
        return -1;
    }

    memset( &response, 0, sizeof( response ) );
    response.pBuffer = ( uint8_t * ) ( data + 1U + fieldLen );
    response.bufferLen = size - 1U - fieldLen;

    ( void ) HTTPClient_ReadHeader( &response, ( const char * ) ( data + 1 ), fieldLen, &pValue, &valueLen );

    if( pValue != NULL )
    {
        /* The returned value must lie inside the response buffer. */
        if( ( ( const uint8_t * ) pValue < response.pBuffer ) ||
            ( ( const uint8_t * ) pValue + valueLen > response.pBuffer + response.bufferLen ) )
        {
            __builtin_trap();
        }
    }

    return 0;
}
