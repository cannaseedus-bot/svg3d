"""Stage two narrow updates to the external daemon/launcher for review."""
from pathlib import Path
import hashlib
import json

root = Path.home() / '.knumatic'
stage = Path(__file__).resolve().parents[1] / '.runtime' / 'daemon-routing-update'
stage.mkdir(parents=True, exist_ok=True)
server = root / 'base44/mcp/server.mjs'
launcher = root / 'micronaut/models.ps1'
text = server.read_text(encoding='utf-8')
old = "          agent_id: { type: 'string', description: 'Optional agent ID from the KuhulAgents server"
new = "          allow_fallback: { type: 'boolean', description: 'Defaults to true. Set false to preserve a named agent failure without routing to another backend.' },\n" + old
assert text.count(old) == 1
text = text.replace(old, new)
old = "    const agentId = typeof args?.agent_id === 'string' ? args.agent_id.trim() : null;"
assert text.count(old) == 1
text = text.replace(old, old + "\n    const allowFallback = args?.allow_fallback !== false;")
old = "const r = await fetch('http://127.0.0.1:8789/api/chat', {"
# Both named-agent tools use the configured host address.
text = text.replace(old, "const r = await fetch(`${process.env.KUHUL_AGENTS_URL ?? 'http://127.0.0.1:8789'}/api/chat`, {")
old = """          signal: AbortSignal.timeout(90000),
        });
        if (r.ok) {
          const data = await r.json();
          if (data.content && data.source !== 'anthropic_required') {"""
new = """          signal: AbortSignal.timeout(allowFallback ? 90000 : 210000),
        });
        const data = await r.json();
        if (!allowFallback && (!r.ok || data.success === false || !data.content || data.source === 'anthropic_required')) {
          return { isError: true, content: [{ type: 'text', text: JSON.stringify({ ...data, error: data.error ?? `Selected agent failed (HTTP ${r.status})`, agent_id: agentId, fallback: false }) }] };
        }
        if (r.ok) {
          if (data.content && data.source !== 'anthropic_required') {"""
assert text.count(old) == 1
text = text.replace(old, new)
old = "      } catch { /* agents server not running — fall through to default routing */ }"
new = """      } catch (error) {
        if (!allowFallback) return { isError: true, content: [{ type: 'text', text: JSON.stringify({ error: `Selected agent unavailable: ${error.message}`, agent_id: agentId, fallback: false }) }] };
      }"""
assert text.count(old) == 1
text = text.replace(old, new)
launch_text = launcher.read_text(encoding='utf-8-sig')
old = '                              -PassThru'
assert launch_text.count(old) == 1
launch_text = launch_text.replace(old, '                              -WindowStyle Hidden `\n' + old)
updates = []
for destination, content in [(server, text), (launcher, launch_text)]:
    original = destination.read_bytes()
    (stage / (destination.name + '.original')).write_bytes(original)
    staged = stage / destination.name
    staged.write_text(content, encoding='utf-8')
    updates.append({'destination': str(destination), 'staged': str(staged), 'original_sha256': hashlib.sha256(original).hexdigest()})
(stage / 'manifest.json').write_text(json.dumps(updates, indent=2), encoding='utf-8')
print(f'Staged {len(updates)} updates in {stage}')
