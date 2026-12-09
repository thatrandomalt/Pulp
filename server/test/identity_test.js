// Who is who: ids are on everyone's people list, so joining with the leader's id must not get its host controls;
// the leader coming back with the token the server gave it keeps its role (protocol.ts "token").
//   node test/identity_test.js           the dedicated server (npm run build first)
//   node test/identity_test.js <exe>     Pulp's built-in host: client/dev/harness/t_host.exe
const assert = require("assert");
const { spawn } = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");
const WebSocket = require("ws");

const PORT = 18478, PW = "server-pw";
const exe = process.argv[2];
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "pulp-idtest-"));   // (the built-in host's log goes there)
const env = { ...process.env, PORT: String(PORT), PULP_PASSWORD: PW, TEMP: tmp, TMP: tmp };
const srv = spawn(exe ? path.resolve(exe) : process.execPath, exe ? [] : [path.join(__dirname, "../dist/server.js")], { env, stdio: "ignore" });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const waitFor = async (f, ms = 3000) => {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(20)) if (f()) return true;
  return false;
};

// Joins room ID as `id`; resolves once the server answers (welcome or error), keeping every message.
function connect(id, extra = {}, t = "join_room") {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(`ws://localhost:${PORT}`);
    const c = { ws, msgs: [], closed: false };
    ws.on("open", () => ws.send(JSON.stringify({ t, room: "ID", session: "ID", password: PW, caps: ["notes.merge", "token"], user: { id, name: id }, ...extra })));
    ws.on("message", (m) => {
      const msg = JSON.parse(m.toString());
      c.msgs.push(msg);
      if (msg.t === "token") {   // (the engine takes it by its text, before anything could log it)
        assert.ok(m.toString().startsWith('{"t":"token","token":"'), "the token message's text");
        c.token = msg.token;
      }
      if (!c.answer && (msg.t === "welcome" || msg.t === "error")) { c.answer = msg; resolve(c); }
    });
    ws.on("close", () => { c.closed = true; resolve(c); });
    ws.on("error", reject);
  });
}
const presence = (c) => [...c.msgs].reverse().find((m) => m.t === "presence");
const peer = (c, id) => presence(c)?.peers.find((p) => p.id === id);

(async () => {
  for (let i = 0; ; i++) {
    try { await fetch(`http://localhost:${PORT}/health`); break; } catch (e) { if (i > 50) throw e; await sleep(100); }
  }
  const a = await connect("leader");
  assert.strictEqual(a.answer.role, "leader", "the creator leads");
  assert.match(a.token ?? "", /^[0-9a-f]{64}$/, "a client that asks gets a token");
  const b = await connect("member");
  assert.strictEqual(b.answer.role, "member");
  assert.ok(!JSON.stringify(b.msgs).includes(a.token), "nobody else sees it");

  // The leader's id is on everyone's people list: join with it, with no token or a made-up one.
  for (const extra of [{}, { resume: "0".repeat(64) }]) {
    const m = await connect("leader", extra);
    if (m.answer?.t === "welcome") {
      m.ws.send(JSON.stringify({ t: "admin", action: "kick", id: "member" }));
      const kicked = await waitFor(() => b.closed, 1000);
      assert.fail(`joining with the leader's id got in${kicked ? " and removed a member with the leader's host controls" : ""}`);
    }
    assert.strictEqual(m.answer?.code, "id_taken", "refused");
    assert.ok(await waitFor(() => m.closed), "and hung up on");
  }
  if (!exe) assert.strictEqual((await connect("leader", {}, "join")).answer.code, "id_taken", "the session-code way in too");
  assert.ok(!a.closed && !b.closed, "nobody was thrown out");

  // The leader's connection dropped and the server hasn't noticed yet: it comes back with its token.
  const a2 = await connect("leader", { resume: a.token });
  assert.strictEqual(a2.answer.role, "leader", "the reconnect keeps the leader's role");
  assert.ok(await waitFor(() => a.closed), "the old connection is closed");
  assert.ok(a2.token && a2.token !== a.token, "a new token each time");
  assert.strictEqual(presence(b).peers.filter((p) => p.id === "leader").length, 1, "one person per id");
  a2.ws.send(JSON.stringify({ t: "admin", action: "sync_only", id: "member", on: true }));
  assert.ok(await waitFor(() => peer(b, "member")?.sync), "the host controls work after it");
  a2.ws.send(JSON.stringify({ t: "admin", action: "sync_only", id: "member", on: false }));
  assert.ok(await waitFor(() => !peer(b, "member")?.sync));
  assert.strictEqual((await connect("leader", { resume: a.token })).answer.code, "id_taken", "a used token is spent");

  // A member's reconnect keeps sync-only (and gets no leader role).
  a2.ws.send(JSON.stringify({ t: "admin", action: "sync_only", id: "member", on: true }));
  assert.ok(await waitFor(() => peer(b, "member")?.sync));
  const b2 = await connect("member", { resume: b.token });
  assert.strictEqual(b2.answer.role, "member");
  assert.ok(await waitFor(() => b.closed && peer(b2, "member")?.sync), "sync-only sticks");

  // Once the leader has left, its id is free again: the role stays with whoever leads now.
  a2.ws.close();
  assert.ok(await waitFor(() => peer(b2, "member")?.role === "leader"), "the member leads after the leader left");
  assert.strictEqual((await connect("leader")).answer.role, "member", "a free id can be used again, as a member");

  console.log(`identity_test ok (${exe ? path.basename(exe) : "dedicated server"})`);
})().then(() => 0, (e) => { console.error(e); return 1; }).then((code) => {
  srv.kill();
  setTimeout(() => { fs.rmSync(tmp, { recursive: true, force: true }); process.exit(code); }, 300);
});
