/* Profile cache and ordered conversation events. Authentication stays server-side. */
(() => {
  let profile = null, replaying = false, queue = Promise.resolve();
  const db = new Promise((resolve, reject) => {
    const request = indexedDB.open('kuhul-profiles', 1);
    request.onupgradeneeded = () => {
      request.result.createObjectStore('profiles', {keyPath:'id'});
      const events = request.result.createObjectStore('events', {keyPath:'sequence', autoIncrement:true});
      events.createIndex('user', 'user');
    };
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
  async function save(store, value) {
    const database = await db;
    return new Promise((resolve,reject) => {
      const tx=database.transaction(store,'readwrite');tx.objectStore(store).put(value);
      tx.oncomplete=resolve;tx.onerror=()=>reject(tx.error);
    });
  }
  async function history() {
    await queue;
    if(!profile)return [];
    const database=await db;
    return new Promise((resolve,reject)=>{
      const request=database.transaction('events').objectStore('events').index('user').getAll(profile.id);
      request.onsuccess=()=>resolve(request.result);request.onerror=()=>reject(request.error);
    });
  }
  const originalAdd=window.add;
  window.add=function(kind,text){
    originalAdd(kind,text);
    if(profile && !replaying){
      const event={schema:'kuhul.chat-event.v1',user:profile.id,role:kind,text,time:new Date().toISOString()};
      queue=queue.then(()=>save('events',event)).catch(()=>{document.querySelector('#account-status').textContent='History could not be saved';});
    }
  };
  async function replay(){
    await queue;const events=await history();
    replaying=true;
    try{document.querySelector('#messages').replaceChildren();events.forEach(e=>originalAdd(e.role,e.text));}
    finally{replaying=false;}
  }
  window.kuhulHistory={replay,events:history};
  document.querySelector('#replay-history').onclick=()=>replay().catch(()=>{document.querySelector('#account-status').textContent='History unavailable';});
  document.querySelector('#logout').onclick=async()=>{
    const r=await fetch('/auth/logout',{method:'POST'});if(!r.ok)return;
    profile=null;document.querySelector('#messages').replaceChildren();location.reload();
  };
  async function init(){
    const r=await fetch('/auth/me',{cache:'no-store'});
    if(!r.ok)return;
    profile=await r.json();await save('profiles',profile);
    document.querySelector('#account-status').textContent=profile.name+' · history saved on this browser';
    document.querySelector('#google-login').hidden=true;
    document.querySelector('#logout').hidden=false;document.querySelector('#replay-history').hidden=false;
    await replay();
  }
  init().catch(()=>{document.querySelector('#account-status').textContent='Sign-in service unavailable';});
})();
