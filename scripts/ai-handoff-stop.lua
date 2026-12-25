-- ai-handoff-stop: stop a running ai-handoff watcher.
--
-- Clears the flag the watcher checks on every poll; its pending
-- timeout callback then exits silently. Safe to run when no
-- watcher is active.
dfhack.ai_handoff_active = nil
print('[ai-handoff] stop requested')
