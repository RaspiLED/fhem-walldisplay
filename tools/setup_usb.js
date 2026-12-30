// Setup over the USB cable with Web Serial (Chrome or Edge on a computer). tools/make_page.py puts this into the page.
var port,reader,buf='',wait=null,bar=el('div',document.body,{});document.body.insertBefore(bar,f);
var hello=el('p',bar,{textContent:T('Das Display per USB anschließen, dann verbinden. Die Eingaben gehen nur über das Kabel zum Display, nicht ins Internet.','Connect the display over USB, then press the button. What you enter only goes to the display through the cable, not to the internet.')});
var go=el('button',bar,{type:'button',textContent:T('Mit dem Display verbinden','Connect to the display')});
var sleep=function(ms){return new Promise(function(r){setTimeout(r,ms)})};
function take(text){buf+=text;for(var i;(i=buf.indexOf('\n'))>=0;){var l=buf.slice(0,i).trim();buf=buf.slice(i+1);if(l.indexOf('@@SETUP ')==0&&wait){var w=wait;wait=null;w(l.slice(8))}}if(buf.length>9000)buf=''}
async function listen(){var d=new TextDecoder();try{reader=port.readable.getReader();for(;;){var x=await reader.read();if(x.done)break;take(d.decode(x.value,{stream:true}))}}catch(e){}try{reader.releaseLock()}catch(e){}}
async function open(){await port.open({baudRate:115200,bufferSize:4096});listen()}
async function reopen(){try{await reader.cancel()}catch(e){}await sleep(200);try{await port.close()}catch(e){}
var known=await navigator.serial.getPorts();if(known.indexOf(port)<0&&known.length)port=known[0];await open()}
async function command(line,ms){var got=new Promise(function(r){wait=r}),b=new TextEncoder().encode('\n'+line+'\n'),w=port.writable.getWriter();
try{for(var i=0;i<b.length;i+=64){await w.write(b.slice(i,i+64));await sleep(25)}}finally{w.releaseLock()}
return Promise.race([got,sleep(ms).then(function(){return null})])}
async function values(tries,good){for(var i=0;i<tries;i++){try{var j=JSON.parse(await command('setup values',2000));if(good(j))return j}catch(e){if(!port.readable||!port.writable)try{await reopen()}catch(e2){}}await sleep(700)}return null}
async function post(u,b){var t=null;for(var i=0;i<4&&(t===null||t=='length');i++)t=await command(u=='/erase'?'setup erase':'setup save '+b.length+' '+b,3000);
if(t===null||t=='length')throw 0;var ok=t=='ok'||t=='restarting';if(ok)after(u);return{ok:ok,text:t}}
async function after(u){if(u=='/erase'){await sleep(50);msg.textContent=T('Gelöscht. Das Display startet neu.','Erased. The display restarts.');return}
await sleep(5000);var j=await values(45,function(j){return j.setup||j.wifi&&j.mqtt||j.wifi&&++seen>12});
msg.textContent=!j?T('Keine Antwort nach dem Neustart. Was am Display steht, gilt.','No answer after the restart. Please look at the display.'):j.setup?T('WLAN nicht erreicht. Bitte Name und Passwort prüfen und neu verbinden.','Wi-Fi not reached. Please check name and password and connect again.')
:T('Mit dem WLAN verbunden, Adresse ','Connected to Wi-Fi, address ')+j.ip+'. '+(j.mqtt?T('MQTT ist mit FHEM verbunden. Fertig.','MQTT is connected to FHEM. Done.'):T('MQTT ist noch nicht mit FHEM verbunden. Bitte Adresse, Port, Benutzer und Passwort prüfen.','MQTT is not connected to FHEM yet. Please check address, port, user and password.'))}
var seen=0;
go.onclick=async function(){try{port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a},{usbVendorId:0x10c4},{usbVendorId:0x1a86},{usbVendorId:0x0403}]})}catch(e){return}
go.disabled=true;msg.textContent=T('Verbinde ...','Connecting ...');
try{await open()}catch(e){msg.textContent=T('Der Anschluss ist belegt. Bitte andere Programme schließen, die ihn benutzen.','The port is in use. Please close other programs that use it.');go.disabled=false;return}
var j=await values(12,function(j){return j.ready});
if(!j){msg.textContent=T('Keine Antwort. Das Display braucht die Firmware ab 0.7.0.','No answer. The display needs firmware 0.7.0 or newer.');go.disabled=false;try{await reader.cancel();await sleep(200);await port.close()}catch(e){}return}
bar.hidden=true;msg.textContent='';build(j.values,j.networks)};
if(!navigator.serial){go.disabled=true;msg.textContent=T('Dieser Browser kann kein USB. Bitte Chrome oder Edge am Rechner benutzen.','This browser cannot use USB. Please use Chrome or Edge on a computer.')}
