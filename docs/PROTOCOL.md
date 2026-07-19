# ClipMirror protocol 1

Each TCP connection carries zero or more independently authenticated encrypted
frames. Multi-byte integers use network byte order.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | ASCII magic `CLM1` |
| 4 | 1 | Protocol version `1` |
| 5 | 16 | Origin device ID |
| 21 | 8 | Origin sequence number |
| 29 | 24 | Random `crypto_secretbox` nonce |
| 53 | 4 | Ciphertext length |
| 57 | variable | Secretbox ciphertext and 16-byte authenticator |

The plaintext is validated UTF-8 without a terminating NUL. Maximum plaintext
length is 4 MiB. A fresh random 192-bit nonce is generated for every frame.

The sender's source clipboard is converted to UTF-8. The receiver decrypts and
validates the frame, marks the payload hash as an expected self-write, converts
UTF-8 into its native clipboard representation, and writes it. The resulting
local clipboard notification is suppressed rather than rebroadcast.

Protocol 1 uses a group pre-shared key. Future protocol versions should add a
pairing transcript, per-device keys, replay windows and forward secrecy.

