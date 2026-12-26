import {toolInputs,toolOutputs} from '../lib/workspace-tool-adapters';
const id=location.pathname.slice(1,-5);
const fields=()=>{
  if(id==='editor'){
    const page=(window as any).desktopEditor;
    const field={id:'document',label:'Current document',...page};
    return {inputs:page?[field]:[],outputs:page?[field]:[]};
  }
  const inputs=toolInputs(document,id);
  const outputs=toolOutputs(document,id);
  return {inputs,outputs};
};
Object.assign(window,{jupiterTool:{
  describe(){
    const {inputs,outputs}=fields();
    return {id, inputs:inputs.map(x=>x.label), outputs:outputs.map(x=>x.label)};
  },
  send(n:number, text:string){
    const f=fields().inputs[n];
    if(!f?.write)return false;
    f.write(text);
    return true;
  },
  result(n:number) { return fields().outputs[n]?.read()??null; }
}});
