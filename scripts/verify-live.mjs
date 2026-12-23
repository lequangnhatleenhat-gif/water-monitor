import fs from 'node:fs';
const base = 'https://water-monitor-cgci.onrender.com';
const env = Object.fromEntries(fs.readFileSync(new URL('../.env.local', import.meta.url), 'utf8').trim().split(/\r?\n/).map(line => { const i = line.indexOf('='); return [line.slice(0,i), line.slice(i+1)]; }));
const sleep = ms => new Promise(resolve=>setTimeout(resolve,ms));
const results = [];
function record(step, data) { const item={time:new Date().toISOString(),step,...data}; results.push(item); console.log(JSON.stringify(item)); }
async function api(path, payload, key) {
  const res = await fetch(base + '/api/' + path, {method: payload ? 'POST' : 'GET', headers: {...(payload ? {'Content-Type':'application/json'} : {}),...(key ? {'X-Admin-Key':key} : {})},body:payload ? JSON.stringify(payload) : undefined,signal:AbortSignal.timeout(15000)});
  if (!res.ok) throw Error(path + ' HTTP ' + res.status);
  return res.json();
}
async function untilStatus(predicate, ms=45000) {
  const deadline=Date.now()+ms;
  while(Date.now()<deadline) { const s=await api('status'); if(predicate(s))return s; await sleep(1500); }
  throw Error('Timed out waiting for device confirmation');
}
async function setControl(payload) {
  const command=await api('control',payload,env.WATER_ADMIN_KEY);
  const status=await untilStatus(s=>s.connected && s.appliedRevision===command.revision);
  return {command,status};
}
let baseline;
let changed=false;
try {
  let health;
  for(let n=0;n<60;n++) {
    try { health=await api('health'); if(health.status==='UP' && health.protocol==='2') break; } catch {}
    record('waiting-for-protocol-2',{attempt:n+1}); await sleep(5000);
  }
  if(!health || health.protocol!=='2') throw Error('New backend is not ready');
  record('backend-ready',health);
  baseline=await untilStatus(s=>s.connected && s.waterSensorOk && s.tiltSensorOk,30000);
  record('device-online',baseline);
  const reject=await fetch(base+'/api/control',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({pumpMode:'ON'})});
  if(reject.status!==401)throw Error('Unauthenticated control was not rejected');
  record('unauthenticated-control-rejected',{http:reject.status});
  changed=true;
  const test=await setControl({pumpMode:'AUTO',waterThreshold:71,tiltThreshold:6});
  record('threshold-command-confirmed',test);
  if(process.argv.includes('--allow-relay')) {
    try {
      const command=await api('control',{pumpMode:'ON'},env.WATER_ADMIN_KEY);
      const status=await untilStatus(s=>s.connected && s.appliedRevision===command.revision && s.pumpRunning===true,15000);
      record('relay-on-confirmed',{command,status});
      await sleep(1000);
    } finally {
      const off=await setControl({pumpMode:'OFF'});
      if(off.status.pumpRunning!==false) {
        off.status=await untilStatus(s=>s.connected && s.pumpRunning===false);
      }
      record('relay-off-confirmed',off);
    }
  }
  const history=await api('history'); record('history-readable',{count:history.length});
} catch(error) {
  record('failure',{message:error.message}); process.exitCode=1;
} finally {
  if(changed) {
    try { record('restored-auto-and-thresholds',await setControl({pumpMode:'AUTO',waterThreshold:baseline.waterThreshold,tiltThreshold:baseline.tiltThreshold})); }
    catch(error) { record('restore-failure',{message:error.message}); process.exitCode=1; }
  }
  fs.mkdirSync(new URL('../target/',import.meta.url),{recursive:true});
  fs.writeFileSync(new URL('../target/live-verification.json',import.meta.url),JSON.stringify(results,null,2));
}


