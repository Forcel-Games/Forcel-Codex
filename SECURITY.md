# Security

Forcel Codex is an independent community project, not an OpenAI product. The repository contains no user-specific tokens or passwords. The firmware currently uses undocumented ChatGPT device-authorization endpoints and the internal `/backend-api/wham/usage` route. OpenAI’s current [Sign in with ChatGPT guide](https://developers.openai.com/siwc/token-sharing-open-source/sign-in) describes a different OAuth registration and PKCE flow; the [supported inference guide](https://developers.openai.com/siwc/token-sharing-open-source/models-and-inference) says to use the public Responses API, not `backend-api` routes. There is no documented public quota endpoint. Treat sign-in and quota reading as experimental; they may stop working or be refused.

The firmware stores the resulting session in ESP32 NVS without flash encryption enabled by this project. Keep the board under your physical control.

During initial setup, the `FORCEL-CODEX` access point is open. Configure Wi-Fi in a private place; the setup portal closes after a successful connection. Before authorizing, confirm that you started the flow and that the displayed name and code belong to your board.

Do not publish tokens, pairing codes, Wi-Fi passwords, memory dumps, or logs from real accounts. If you lose the board, revoke its sessions from OpenAI’s security controls and contact support if you suspect unauthorized access. To report a project vulnerability, use **Report a vulnerability** on the repository’s GitHub Security tab if enabled.
