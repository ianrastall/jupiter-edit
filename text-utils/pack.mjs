import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import { createRequire } from 'node:module';

const [site, root] = process.argv.slice(2).map(p => path.resolve(p));
const { tools } = await import(pathToFileURL(path.join(site, 'src/data/tools.ts')));
const require = createRequire(path.join(site, 'package.json'));
const source = path.join(root, 'site');
fs.mkdirSync(source, {recursive:true});
for (const name of ['src','public','astro.config.mjs','package.json','tsconfig.json']) {
  fs.cpSync(path.join(site,name),path.join(source,name),{recursive:true});
}
const modules = path.join(source,'node_modules');
if (!fs.existsSync(modules)) fs.symlinkSync(path.join(site,'node_modules'),modules,'junction');
const layout = path.join(source,'src/layouts/BaseLayout.astro');
const html = fs.readFileSync(layout,'utf8')
  .replace(/<script is:inline define:vars=\{\{ analyticsPageTitle:[\s\S]*?<\/script>/,'')
  .replace('window.self !== window.top && new URLSearchParams','new URLSearchParams')
  .replace('</head>',`<style is:global>
    .site-header,.site-footer,.sidebar,a[href="/tools.html"],.editor-return {display:none!important}
    .workspace {display:block!important} .workspace-content {min-width:0}
    .external-notice {display:block!important}
    </style></head>`)
  .replace('</body>', '<script>import "../scripts/desktop";</script></body>');
if (html.includes('googletagmanager')) throw Error('Unexpected analytics template');
fs.writeFileSync(layout,html);
fs.copyFileSync(new URL('./desktop.ts',import.meta.url),path.join(source,'src/scripts/desktop.ts'));
fs.appendFileSync(path.join(source,'src/scripts/editor-workspace.ts'),`
Object.assign(window, {desktopEditor: {
  read: () => view.state.doc.toString(),
  write: (text:string) => newDocument(text, 'Jupiter.txt')
}});
`);
const cli=path.join(site,'node_modules/astro/bin/astro.mjs');
const result=spawnSync(process.execPath,[cli,'build'],{cwd:source,stdio:'inherit',env:{...process.env,ASTRO_TELEMETRY_DISABLED:'1'}});
if(result.status!==0)throw Error('Astro build failed');
const output=path.join(root,'content');
fs.mkdirSync(output,{recursive:true});
for (const name of ['_astro','editor.html','unicode-names.json','editor-third-party-notices.txt','favicon.svg',...tools.map(t=>t.id+'.html')]) {
  fs.cpSync(path.join(source,'dist',name),path.join(output,name),{recursive:true});
}
fs.writeFileSync(path.join(output,'catalogue.json'),JSON.stringify(tools));
const license = ['Text Utilities · third-party notices\n'];
for(const pkg of Object.keys({...require('./package.json').dependencies,...require('./package.json').devDependencies})){
  const dir=path.join(modules,pkg);
  for(const file of fs.readdirSync(dir).filter(f=>/^licen[sc]e(\.\w+)?$/i.test(f))){
    if(fs.statSync(path.join(dir,file)).isFile())license.push(pkg,fs.readFileSync(path.join(dir,file),'utf8'));
  }
}
fs.writeFileSync(path.join(output,'notices.txt'),license.join('\n'));
console.log('Bundled',tools.length,'tools and the recipe editor.');
