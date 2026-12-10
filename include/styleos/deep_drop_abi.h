#ifndef STYLEOS_DEEP_DROP_ABI_H
#define STYLEOS_DEEP_DROP_ABI_H
/* x86-64 INT 0x80. RBX is the gesture or transfer id. RCX/RDX are
 * private data address and length for OFFER/READ, zero otherwise.
 * RAX returns dd_status. RDX returns the offered id or the byte count
 * only on success, zero on all other results. No caller-supplied identity. */
#define DD_CALL_OFFER  0x110
#define DD_CALL_ACCEPT 0x111
#define DD_CALL_READ   0x112
#define DD_CALL_FINISH 0x113
#define DD_CALL_CANCEL 0x114
/* Stream: BEGIN uses RCX=0, RDX=total bytes. INFO returns total.
 * WRITE/CHUNK use the existing private buffer convention. */
#define DD_CALL_STREAM_BEGIN 0x115
#define DD_CALL_STREAM_INFO  0x116
#define DD_CALL_STREAM_WRITE 0x117
#define DD_CALL_STREAM_CHUNK 0x118
/* Typed stream BEGIN operations share the same total-length convention.
 * Types are untrusted hints, never permissions or proof of content validity. */
#define DD_CALL_STREAM_BEGIN_TEXT  0x119
#define DD_CALL_STREAM_BEGIN_FILE  0x11a
#define DD_CALL_STREAM_BEGIN_IMAGE 0x11b
#define DD_CALL_STREAM_TYPE        0x11c
#define DD_CALL_STREAM_PROGRESS    0x11d
#define DD_CALL_DECLINE 0x11e /* source rejects an authenticated gesture */
/* Optional confirmation handshake; old FINISH remains transport-only. */
#define DD_CALL_COMMIT_PREPARE 0x11f
#define DD_CALL_COMMIT_OK 0x124
#define DD_CALL_COMMIT_FAIL 0x125
#define DD_CALL_RECEIPT 0x126
#define DD_CALL_STREAM_SEAL_EMPTY 0x127
#define DD_CALL_FILE_NAME 0x128
#define DD_CALL_REPLACE 0x129 /* target explicitly approves existing WRITE grant */
#define DD_CALL_REPLACE_RESULT 0x12a /* target-only durable result */
#define DD_CALL_CREATE 0x12b /* target consents to previously admitted destination */
#define DD_FILE_NAME_LIMIT 255
#define DD_TYPE_BYTES 0
#define DD_TYPE_UTF8  1
#define DD_TYPE_FILE  2
#define DD_TYPE_IMAGE 3
#define DD_STREAM_OFFER 3
/* NWC input wire kind 4. Code selects the message, bytes[0..7] are
 * the nonzero little-endian id. No text or kernel addresses in the queue. */
#define DD_EVENT_KIND 4
#define DD_REQUEST_TEXT 1
#define DD_TEXT_OFFER 2
#define DD_CANCEL_NOTICE 4 /* trusted precommit cancellation, transfer id */
#define DD_TEXT_LIMIT 1024
#endif
