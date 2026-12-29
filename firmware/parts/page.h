// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Made from page.html by tools/make_page.py
static const char PAGE[] = R"page(<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Wall Display</title><style>
body{font:16px/1.4 sans-serif;margin:0 auto;max-width:32em;padding:12px;background:#f4f4f4;color:#111}
fieldset{background:#fff;border:1px solid #ccc;border-radius:8px;margin:0 0 14px;padding:10px 14px}legend{font-weight:700}
label{display:block;margin:10px 0 2px}input,select,button{font:inherit;box-sizing:border-box;width:100%;padding:9px;border:1px solid #888;border-radius:6px;background:#fff;color:#111}
input[type=checkbox]{width:auto;margin-right:6px}small{color:#555;display:block}.bad{border:2px solid #c00}button{background:#1e5a9a;color:#fff;border:0;padding:13px}
#msg{font-weight:700;margin:12px 0}summary{cursor:pointer;font-weight:700;padding:4px 0}.r{background:#8a1f1f;margin-top:24px}
</style></head><body><h2>Wall Display</h2><form id="f"></form><div id="msg" role="status"></div><script>
var D=(navigator.language||'').slice(0,2)=='de';function T(d,e){return D?d:e}
var Z=[['','Europe/Berlin'],['GMT0BST,M3.5.0/1,M10.5.0','Europe/London'],['WET0WEST,M3.5.0/1,M10.5.0','Europe/Lisbon'],['CET-1CEST,M3.5.0,M10.5.0/3','Europe/Paris, Vienna, Zurich, Rome'],['EET-2EEST,M3.5.0/3,M10.5.0/4','Europe/Helsinki, Athens'],['MSK-3','Europe/Moscow'],['UTC0','UTC'],['EST5EDT,M3.2.0,M11.1.0','America/New_York'],['CST6CDT,M3.2.0,M11.1.0','America/Chicago'],['MST7MDT,M3.2.0,M11.1.0','America/Denver'],['PST8PDT,M3.2.0,M11.1.0','America/Los_Angeles'],['IST-5:30','Asia/Kolkata'],['CST-8','Asia/Shanghai'],['JST-9','Asia/Tokyo'],['AEST-10AEDT,M10.1.0,M4.1.0/3','Australia/Sydney'],['NZST-12NZDT,M9.5.0,M4.1.0/3','Pacific/Auckland']];
var f=document.getElementById('f'),msg=document.getElementById('msg');
function el(t,p,a){var e=document.createElement(t);for(var k in a)e[k]=a[k];p.appendChild(e);return e}
function box(t,det){if(det){var d=el('details',el('fieldset',f,{}),{});el('summary',d,{textContent:t});return d}var b=el('fieldset',f,{});el('legend',b,{textContent:t});return b}
function add(p,n,t,V,o){o=o||{};el('label',p,{textContent:t,htmlFor:n});var i;
if(o.list){i=el('select',p,{id:n,name:n});o.list.forEach(function(x){el('option',i,{value:x[0],textContent:x[1]})})}
else i=el('input',p,{id:n,name:n,type:o.secret?'password':'text',maxLength:o.max||64,autocomplete:'off',autocapitalize:'none',spellcheck:false});
if(o.secret){if(V[n]){i.placeholder=T('gespeichert, leer lassen = behalten','saved, leave empty to keep');var l=el('label',p,{});el('input',l,{type:'checkbox',name:n+'_del',value:'1'});l.appendChild(document.createTextNode(T('löschen','delete')))}}
else{if(o.list&&![].some.call(i.options,function(x){return x.value==V[n]}))el('option',i,{value:V[n],textContent:V[n]});i.value=V[n]}
if(o.hint)el('small',p,{textContent:o.hint});return i}
function build(V,nets){var b=box(T('WLAN','Wi-Fi')),s=add(b,'ssid',T('Name des WLANs (2,4 GHz)','Network name (2.4 GHz)'),V,{max:32});
var dl=el('datalist',b,{id:'nets'});nets.forEach(function(n){el('option',dl,{value:n})});s.setAttribute('list','nets');
add(b,'wifi_pw',T('Passwort','Password'),V,{secret:1});
b=box('FHEM / MQTT');add(b,'host',T('Adresse von FHEM, z.B. 192.168.1.10','Address of FHEM, e.g. 192.168.1.10'),V,{max:100});
add(b,'port','Port',V,{max:5});add(b,'user',T('Benutzer','User'),V);add(b,'mqtt_pw',T('Passwort','Password'),V,{secret:1,max:100});
b=box(T('Anzeige','Display'));add(b,'lang',T('Sprache bis zum ersten Plan','Language until the first plan'),V,{list:[['de','Deutsch'],['en','English']]});add(b,'tz',T('Zeitzone','Time zone'),V,{list:Z});
b=box(T('Gäste-WLAN mit QR-Code (freiwillig)','Guest Wi-Fi with QR code (optional)'),1);add(b,'guest_ssid',T('Name des Gäste-WLANs','Name of the guest network'),V,{max:32});
add(b,'guest_pw',T('Passwort des Gäste-WLANs','Password of the guest network'),V,{secret:1,max:1200,hint:T('Wird am Display angezeigt. Ein Passwort je Monat: 2027-01=Passwort1;2027-02=Passwort2;','Shown on the display. One password per month: 2027-01=password1;2027-02=password2;')});
add(b,'guest_min',T('Monatswechsel: Minuten nach Mitternacht','Change of month: minutes after midnight'),V,{max:4});
b=box(T('Mehr (meist nicht nötig)','More (usually not needed)'),1);
add(b,'client',T('MQTT-Kennung','MQTT client id'),V,{max:32,hint:'define ... MQTT2_DEVICE <'+T('Kennung','id')+'>. '+T('Muss je Display anders sein.','Must differ for each display.')});
add(b,'prefix',T('Anfang der MQTT-Topics','Start of the MQTT topics'),V,{max:48,hint:T('Muss je Display anders sein.','Must differ for each display.')});
add(b,'home',T('Name der Hausautomatisierung','Name of the home automation'),V,{max:16});add(b,'source',T('Quelle der Wetterdaten','Source of the weather data'),V,{max:60});
add(b,'ota_pw',T('Passwort für Updates über WLAN, ab 8 Zeichen','Password for updates over Wi-Fi, from 8 characters'),V,{secret:1,hint:T('Leer: keine Updates über WLAN','Empty: no updates over Wi-Fi')});
add(b,'test_pw',T('Passwort für Bildschirmfotos, ab 16 Zeichen','Password for screenshots, from 16 characters'),V,{secret:1,hint:T('Leer: keine Bildschirmfotos. Der Selbsttest geht auch ohne.','Empty: no screenshots. The self test works without it.')});
el('button',f,{type:'submit',textContent:T('Speichern und neu starten','Save and restart')});
var r=el('button',f,{type:'button',className:'r',textContent:T('Alles löschen','Erase everything')});r.onclick=function(){if(confirm(T('Alle Einstellungen auf dem Display löschen?','Erase all settings on the display?')))send('/erase','')}}
function send(u,b){msg.textContent='...';post(u,b).then(function(r){var t=r.text;[].forEach.call(document.querySelectorAll('.bad'),function(x){x.className=''});
if(r.ok){msg.textContent=T('Gespeichert. Das Display startet neu und verbindet sich.','Saved. The display restarts and connects.');f.hidden=true}
else{var e=document.getElementById(t);msg.textContent=T('Bitte das rot markierte Feld prüfen.','Please check the field marked in red.');if(e){e.className='bad';if(e.closest('details'))e.closest('details').open=true;e.focus()}}}).catch(function(){msg.textContent=T('Keine Verbindung zum Display.','No connection to the display.')})}
f.onsubmit=function(e){e.preventDefault();send('/save',new URLSearchParams(new FormData(f)).toString())};
/*io*/
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b}).then(function(r){return r.text().then(function(t){return{ok:r.ok,text:t}})})}
fetch('/values').then(function(r){return r.json()}).then(function(j){build(j.values,j.networks)}).catch(function(){msg.textContent=T('Bitte die Seite neu laden.','Please reload the page.')});
/*io end*/
</script></body></html>
)page";
