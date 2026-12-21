const {chromium}=require('playwright');
(async()=>{const b=await chromium.launch();const dir=process.argv[2];const fs=require('fs');
for(const f of fs.readdirSync(dir).filter(x=>x.endsWith('.html'))){
 const p=await b.newPage({viewport:{width:794,height:1123},deviceScaleFactor:Number(process.argv[3]||1)});
 await p.goto('file://'+dir+'/'+f);await p.evaluate(()=>document.fonts.ready);
 const ov=await p.evaluate(()=>{const pg=document.querySelector('.page');return pg.scrollHeight-pg.clientHeight});
 console.log(f,'overflow',ov);
 await p.screenshot({path:dir+'/'+f.replace('.html','.png')});
 await p.pdf({path:dir+'/'+f.replace('.html','.pdf'),format:'A4',printBackground:true,preferCSSPageSize:true});
 await p.close();}
await b.close();})();
