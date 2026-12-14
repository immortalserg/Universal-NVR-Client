# Tenda XP2P integration

## References
- https://github.com/tencentyun/iot-p2p-build
- https://github.com/Web3Dave/dreame-vacuum-unlocked
- https://main.qcloudimg.com/raw/document/product/pdf/1131_53390_cn.pdf

The upstream repository describes platform-specific XP2P library builds.
The Dreame integration reports Linux x86_64 static libraries and a separate C sample executable built using Ubuntu 20.04. This is evidence of Linux feasibility, not Tenda compatibility.

## Architecture
Keep ITendaTransport independent of the vendor ABI. Support an optional separately built helper process alongside the existing diagnostic shared-library loader. Do not bundle SDK binaries until redistribution rights and exact ABI are verified.

## Provisioning
Tencent's documented app initialization requires product ID, device name and xp2p_info obtained from the application backend. A Tenda LB UID alone is not evidence of these values or of the selected backend. Determine the actual N3L-8H backend and authorized TDSEE provisioning flow before implementing network commands. Do not reuse Dreame endpoints or credentials.

## Helper contract
Use an explicitly configured absolute executable path, no shell, private stdin for session credentials, bounded JSON control messages, separate media transport, explicit cancellation and timeout. Never log credentials. The helper is not the vendor sample itself; an adapter must implement the contract after ABI and licensing verification.
