# Naroth.Dispatch directive contract v1

Owner opens the normal-profile native Dispatch panel, imports a structured directive, reviews the exact registered destinations and message bodies, and separately approves queue creation. No page interaction, automatic submission or response extraction is part of the router. Registration and Prompt Maker are existing Dispatch store operations.

Plain UTF-8, LF headers, one empty line, exact body (max 240,000 bytes). Example:

    AETHER-DIRECTIVE/1
    Command: Run Aether Swarm
    ID: aether-launch-001

    Your complete directive here.

Allowed commands: Run Naroth Swarm, Run Aether Swarm, Run Parallax IPA Swarm (maps to Parallax), Run all swarms (all projects with registered workers), Continue selected workers (requires Project: exact registered name and Workers: comma-separated unique numbers), Pause all swarms (empty body). All other headers/commands rejected. Membership derives from persistent normal-profile registry; no URL supplied by generator is accepted. Use unique directive IDs; repeated ID/content is refused by the store. Continue generates new reviewed work, never retries an unknown delivery. Pause only pauses; existing emergency stop and resume controls remain separate.

Native integration: include dispatch_router.h after dispatch_store.h; call dr_plan(store, UTF8, byte_length, &error), dr_preview(plan), then dr_commit(store, plan, &error) only after explicit approval; dr_free(plan). Existing registry destinations are rechecked before queueing. dr_history(store, exact_project, &error) gives last 100 batch IDs and receipt-state counts. For atomic multiple-project commit, W1 store must implement dispatch_enqueue nested SAVEPOINT under an outer transaction; original store fails closed without partial jobs. Test with tools/test_dispatch_router.c --atomic on the integrated store. No queue SQL writes bypass dispatch_enqueue.

Optional authenticated local file inbox: only enable with explicit normal-profile owner action using dr_inbox_enable(normal_dispatch_directory,&error). It generates a raw random 32-byte capability key at directive-inbox.key, mode 0600, in a private owner directory (0700). Do not log, expose over HTTP or send the key to remote services. Authorized Naroth local process reads key and computes lowercase HMAC-SHA256 over the exact directive bytes. Envelope format: ASCII AETHER-INBOX/1 followed by LF, 64 lowercase hex characters followed by LF, then exact directive bytes. Write a temporary owner-only regular file in the same directory, fsync, atomic rename to directive-inbox.msg. dr_inbox_plan reads and authenticates only on explicit owner import; it never commits, consumes or executes the envelope. Repeated imports are subject to durable duplicate refusal on owner-approved queue creation. No listener, external commands, background polling, credentials or provider automation. Same-UID capability is not protection against a compromised OS account; private browser must never open the store or inbox. Invalid authentication, symlinks, wrong ownership/mode, oversized input or malformed content fail closed. Linux native implementation; Windows UI parity requires separate implementation and testing.

Native GTK adapter: include `dispatch_router_gtk.h` after GTK; call `dr_ui_import(parent, &dispatch_store, normal_dispatch_directory, private_mode)` from the owner-only panel. It provides structured paste, per-worker review selector with full exact body/destination, local inbox enable/import and durable project history. Keep the original simple plaintext import if desired; no changes to clipboard/review delivery code. W1 owns panel wiring and Windows parity.
