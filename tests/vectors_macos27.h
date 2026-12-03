#ifndef AIRBEIGE_VECTORS_MACOS27_H
#define AIRBEIGE_VECTORS_MACOS27_H

/* Values captured on 2026-12-01 from a classic AirPlay session between macOS
   27.2.1 ("AirPlay/1005.13.5") and shairport-sync 5.6.3, logged with -vvv. The
   machines' names and addresses are replaced with made-up ones, and the
   Apple-Response is re-made to match (below). */

/* OPTIONS request header, as sent (with '=' padding). */
static const char kMacChallenge[] = "XBWKSVnWOKe0hMjWtfYQfQ==";

/* An Apple-Response for kMacChallenge, signed with OpenSSL (PKCS#1 v1.5) for a
   made-up receiver, fe80::aaa:bbbb:cccc:dddd with device ID 02:00:00:00:00:01:
   a 256-byte RSA signature, base64 without padding, as shairport-sync sends it. */
static const char kAppleResponse[] =
    "5AxS0xSAO9FTCwoVoibOgTSmE95ZSKGqTWgNowBhXOMB7QYWVsbkK0xjcuZriBZXymVdafVu1dCq8994+VrW9sk"
    "OpI/kcRKWf/TmfDG6ycJSEsBFPTaX6D5Lw7eFBzvzyoNlz3MlqnaIEXrDRNf51NIhzLHdWDvhFkBiRqVUyo/Wrq"
    "GgIsL2Ho7u8LLd2DWWUvbW8dPdVJ+DFKJy1XGoRYsK6ffkx2pgHxtHM6HINH4bqez+K7yj663PA/Ic8rDwnceOE"
    "I1IeWOcvqjlbYkZbzaERhyCaalIum6GnxQqJN45sIPwWdFHBkpuEURxiFYkfWdZ43cQLfx8K6NO9E1Kdg";

/* ANNOUNCE SDP attributes: the AES key encrypted with RSA-OAEP, and the AES IV. */
static const char kMacRsaAesKey[] =
    "Fld67kfCFA8121KJiHU3ub3paNG4Y/vz58pTRFMRmZTPBtltSs9CW28Id/rq8bF7IyA62N1sWUs1QunOAREpaZH"
    "njeghPHqa50KT6GM1Z2yTFrqqL2QIaPmaINCzwhicS0Sh/Y7ZUmkJYf0xuPIq1cLQQmzmprfhXwQ4AdrShU/IJq"
    "WPhkfEYeotm1mOzSOOLwcEVCM0dG6OU/NxsX1ZVV9M1BhjP41AZmIq/zqiAfAs3wKaQbTZZMN4FoMY5h4aH3wng"
    "ObPCPgBZlG3pgW6UROTo9ZdUYc01fROB/tkigYykg2x60wOFJHMB6fsyrqEQeF+aExUfVb19IwzCDvplA==";
static const char kMacAesIv[] = "E30nOqNntTu45pB7Sq0WHA==";

/* The complete ANNOUNCE body, rebuilt from the logged hex dump.
   macOS sent it with Content-Length: 671. */
#define MAC_ANNOUNCE_SDP_LENGTH 671
static const char kMacAnnounceSdp[] =
    "v=0\r\n"
    "o=AirTunes 11296121950637343157 0 IN IP6 fe80::1111:2222:3333:4444\r\n"
    "s=AirTunes\r\n"
    "i=Studio iMac\r\n"
    "c=IN IP6 fe80::1111:2222:3333:4444\r\n"
    "t=0 0\r\n"
    "m=audio 0 RTP/AVP 96\r\n"
    "a=rtpmap:96 AppleLossless\r\n"
    "a=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100\r\n"
    "a=rsaaeskey:"
    "Fld67kfCFA8121KJiHU3ub3paNG4Y/vz58pTRFMRmZTPBtltSs9CW28Id/rq8bF7IyA62N1sWUs1QunOAREpaZH"
    "njeghPHqa50KT6GM1Z2yTFrqqL2QIaPmaINCzwhicS0Sh/Y7ZUmkJYf0xuPIq1cLQQmzmprfhXwQ4AdrShU/IJq"
    "WPhkfEYeotm1mOzSOOLwcEVCM0dG6OU/NxsX1ZVV9M1BhjP41AZmIq/zqiAfAs3wKaQbTZZMN4FoMY5h4aH3wng"
    "ObPCPgBZlG3pgW6UROTo9ZdUYc01fROB/tkigYykg2x60wOFJHMB6fsyrqEQeF+aExUfVb19IwzCDvplA==\r\n"
    "a=aesiv:E30nOqNntTu45pB7Sq0WHA==\r\n"
    "a=min-latency:11025\r\n"
    "a=max-latency:88200\r\n";

/* Header values from the same session. */
static const char kMacSetupTransport[] = "RTP/AVP/UDP;unicast;mode=record;timing_port=55381;control_port=60814";
static const char kMacFlushRtpInfo[] = "seq=5518;rtptime=1150881518";

#endif
