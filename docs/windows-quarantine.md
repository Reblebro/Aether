# Windows quarantine prototype (not a release)

Branch: competitive/windows-staging. Parent 6aa7fa4561f944a564084b9c333dac442f221b36, Aether v0.3.4 candidate. This isolated branch does not trigger preview publication; the product remains metadata-only until deliberately integrating verified code.

Quarantine stages one non-executable .pending payload from a bounded input stream, validates size and SHA-256, uses protected current-SID/SYSTEM directory ACL, rejects reparse roots, uses an exclusive lock, flushes and renames atomically, recovers interrupted writes, preserves unrelated files, and revalidates existing payload. Tests run against real Windows filesystem ACLs with synthetic non-executable bytes. Source stream deadline depends on cancellation-aware transport; no network download integration yet. Threat boundary excludes hostile same-user/admin modification and does not treat a file path or digest as authorization.

No automatic installer execution, signature bypass, test root in production, or actual release assets staged. Authenticode publisher identity, signature chain validation, restricted network redirect/download, production staging integration, startup verification, installation/rollback, and trusted launcher migration remain unimplemented. Do not wire this into automatic activation before those gates pass.

Command: dotnet run --project tools/windows-staging-tests/Tests.csproj -c Release. Check exact CI results before merging; if ACL behavior differs under real Windows, refine fail-closed tests and implementation. No physical device evidence.

First fixture run https://github.com/Reblebro/Aether/actions/runs/46566914644 failed closed on the default owner of a newly created temporary file (CheckAcl). The follow-up explicitly assigns the current SID and protected current-SID/SYSTEM ACL on creation for lock and partial payload files; no pre-existing file ACL is relaxed. Rerun all fixtures before adoption.
