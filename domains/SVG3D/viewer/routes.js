(() => {
  const manifest=fetch('/manifest.json').then(r=>{if(!r.ok)throw Error('Manifest unavailable');return r.json();});
  window.kuhulRoute=async function(uri){
    const operation=(await manifest).kuhul.routes[uri];
    if(operation==='history.read')return window.kuhulHistory.events();
    if(operation==='history.replay')return window.kuhulHistory.replay();
    if(operation==='notifications.test'){
      if(!('Notification' in window)||!('serviceWorker' in navigator))throw Error('Notifications are not supported');
      if(await Notification.requestPermission()!=='granted')throw Error('Notifications were not enabled');
      const registration=await navigator.serviceWorker.ready;
      await registration.showNotification('Kuhul',{body:'Notifications are enabled on this device.',tag:'kuhul-test'});
      return {status:'shown'};
    }
    throw Error('Unknown Kuhul URI');
  };
  if('serviceWorker' in navigator)navigator.serviceWorker.register('/sw.js').catch(()=>{});
  document.querySelector('#enable-notifications').onclick=()=>window.kuhulRoute('kuhul://self/notifications/test').catch(e=>{
    document.querySelector('#account-status').textContent=e.message;
  });
})();
