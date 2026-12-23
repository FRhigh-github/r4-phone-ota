#pragma once
static const char SETUP_PAGE[] = R"HTML(<!DOCTYPE html><html lang="ja"><meta name="viewport" content="width=device-width,initial-scale=1"><title>R4 Wi-Fi設定</title>
<style>body{font:16px system-ui;max-width:26em;margin:2em auto;padding:0 1em}input,button{font:inherit;width:100%;box-sizing:border-box;padding:.7em;margin:.3em 0 1em}</style>
<h1>R4 Wi-Fi設定</h1><form method="post" action="/wifi">
<label>Wi-Fi名（2.4GHz）<input name="ssid" maxlength="32" required autocapitalize="none"></label>
<label>Wi-Fiパスワード<input name="pass" maxlength="63" type="password"></label>
<label>更新用PIN（初回は自分で決める 4〜16文字）<input name="pin" minlength="4" maxlength="16" required autocapitalize="none"></label>
<button>保存</button></form></html>)HTML";

static const char MAIN_PAGE[] = R"HTML(<!DOCTYPE html><html lang="ja"><meta name="viewport" content="width=device-width,initial-scale=1"><title>R4 更新</title>
<style>body{font:16px system-ui;max-width:26em;margin:2em auto;padding:0 1em}input,button,a.b{font:inherit;display:block;width:100%;box-sizing:border-box;padding:.8em;margin:.5em 0;text-align:center}a.b{border:1px solid;border-radius:.4em}#s{min-height:3em;white-space:pre-wrap}</style>
<h1>R4 更新</h1><p>今のビルド: <b id="c">…</b><br>最新のビルド: <b id="n">…</b></p>
<a class="b" id="e" target="_blank">コードを編集</a><button id="r">最新を確認</button>
<input id="p" type="password" placeholder="更新用PIN" autocapitalize="none"><button id="u" disabled>書き込む</button><p id="s"></p><p><a href="/setup">Wi-Fiを追加（2つまで）</a></p>
<script>
const $=i=>document.getElementById(i),say=t=>$('s').textContent=t,wait=t=>new Promise(r=>setTimeout(r,t));
let repo,sha,cur,next,busy=false;
try{$('p').value=localStorage.pin||''}catch(e){}
async function gh(p){const r=await fetch('https://api.github.com/repos/'+repo+p,{cache:'no-store'});
 if(r.status==403||r.status==429)throw Error('GitHubの確認回数の上限です。少し待ってください');return r}
async function check(){if(busy)return;busy=true;$('u').disabled=true;$('r').disabled=true;say('確認中…');try{
 const i=await(await fetch('/info')).json();repo=i.repo;cur=i.build;$('c').textContent=cur||'初回(USB)';
 $('e').href='https://'+repo.split('/')[0].toLowerCase()+'.github.io/'+repo.split('/')[1]+'/';
 for(;;){const a=await gh('/actions/workflows/build.yml/runs?per_page=1');const w=a.ok&&(await a.json()).workflow_runs[0];
  if(w&&w.status!='completed'){say('GitHubでビルド中…（20秒ごとに確認）');await wait(20000);continue}
  const bad=w&&w.conclusion!='success';
  const f=await gh('/commits/firmware');if(!f.ok){say(bad?'ビルド失敗。GitHubのActionsでエラーを確認':'まだビルドがありません');break}
  const d=await f.json();sha=d.sha;next=+(d.commit.message.match(/build (\d+)/)||[])[1];$('n').textContent=next;
  $('u').disabled=false;say(bad?'最新のコードはビルド失敗。1つ前の成功版なら書き込めます':next==cur?'最新です':'新しいビルドがあります。「書き込む」を押すか、ボードのRESETを1回押す');break}
}catch(e){say('エラー: '+e.message)}$('r').disabled=false;busy=false}
async function update(){if(busy)return;busy=true;try{await write()}finally{busy=false}}
async function write(){$('u').disabled=$('r').disabled=true;say('開始します…');try{
 const r=await fetch('/update',{method:'POST',body:new URLSearchParams({sha,pin:$('p').value})});
 if(!r.ok)throw Error(await r.text());try{localStorage.pin=$('p').value}catch(e){}
 say('書き込み中。電源を切らないでください（1〜2分）');await wait(20000);
 for(let k=0;k<40;k++){try{const c=new AbortController,t=setTimeout(()=>c.abort(),4000);
   const i=await(await fetch('/info',{cache:'no-store',signal:c.signal})).json();clearTimeout(t);
   $('c').textContent=cur=i.build;say(cur==next?'完了！ ビルド'+cur+'で動いています':'失敗。前のビルドのままです（LEDのERR表示を確認）');$('u').disabled=$('r').disabled=false;return}catch(e){}await wait(4000)}
 say('応答がありません。LEDに出るIPアドレスを確認してください');
}catch(e){say('エラー: '+e.message)}$('u').disabled=$('r').disabled=false}
$('r').onclick=check;$('u').onclick=update;check();
document.addEventListener('visibilitychange',()=>{if(!document.hidden)check()});
</script></html>)HTML";
