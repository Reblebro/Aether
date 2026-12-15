# Paced Fleet sends

In Fleet, choose the worker chats, type a prompt, and enable **Space out sends (one at a time)** before pressing **Send selected**. This mode stages one editor at a time and waits 750 ms after each local result before staging the next. Unchecked keeps normal dispatch; Check readiness is unchanged.

A send click is not proof of delivery. A timeout is not proof that nothing was received. Check the affected conversation before manually retrying; Fleet never retries an ambiguous send automatically. This mode reduces local burstiness but does not bypass or alter service limits.

The offline WebKit fixture checks twelve exact, single deliveries and measures spacing without contacting a ChatGPT service.
