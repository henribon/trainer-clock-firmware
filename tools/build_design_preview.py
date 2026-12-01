"""Gera design/telas-simples.html: prévia das telas do relógio desenhada com a fonte de verdade
(glcdfont 5x7 do TFT_eSPI, a mesma do firmware) em 240x240, ampliada 2x.

Uso: python tools/build_design_preview.py   (precisa de .pio/libdeps, ou seja, ter rodado pio run)
"""
import base64, html as H, pathlib, re

ROOT = pathlib.Path(__file__).resolve().parent.parent
font_c = (ROOT / ".pio/libdeps/relogio/TFT_eSPI/Fonts/glcdfont.c").read_text(encoding="utf-8")
body = font_c[font_c.index("{") + 1:font_c.index("};")]
font = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}", body)]
assert len(font) == 256 * 5, len(font)

def gif(name):
    return "data:image/gif;base64," + base64.b64encode((ROOT / "data/m" / f"{name}.gif").read_bytes()).decode()

# Datas da etiqueta (proposta). F = feriado (etiqueta cheia), C = comemorativa (contorno).
DATES = [
    ("01/01", "F", "Confraternização Universal", "ANO NOVO"),
    ("06/01", "C", "Dia de Reis", "DIA DE REIS"),
    ("25/01", "F", "Aniversário de São Paulo (municipal)", "ANIVERSARIO DE SP"),
    ("27/02", "C", "Dia do Pokémon", "DIA DO POKEMON"),
    ("08/03", "C", "Dia Internacional da Mulher", "DIA DA MULHER"),
    ("15/03", "C", "Dia do Consumidor", "DIA DO CONSUMIDOR"),
    ("20/03", "C", "Dia Internacional da Felicidade", "DIA DA FELICIDADE"),
    ("22/03", "C", "Dia Mundial da Água", "DIA DA AGUA"),
    ("01/04", "C", "Dia da Mentira", "DIA DA MENTIRA"),
    ("07/04", "C", "Dia Mundial da Saúde", "DIA DA SAUDE"),
    ("19/04", "C", "Dia dos Povos Indígenas", "DIA DOS POVOS INDIGENAS"),
    ("21/04", "F", "Tiradentes", "TIRADENTES"),
    ("22/04", "C", "Dia da Terra", "DIA DA TERRA"),
    ("23/04", "C", "Dia Mundial do Livro", "DIA DO LIVRO"),
    ("01/05", "F", "Dia do Trabalho", "DIA DO TRABALHO"),
    ("05/06", "C", "Dia do Meio Ambiente", "DIA DO MEIO AMBIENTE"),
    ("12/06", "C", "Dia dos Namorados", "DIA DOS NAMORADOS"),
    ("24/06", "C", "São João", "SAO JOAO"),
    ("09/07", "F", "Revolução Constitucionalista (estadual SP)", "REVOLUCAO DE 32"),
    ("13/07", "C", "Dia do Rock", "DIA DO ROCK"),
    ("20/07", "C", "Dia do Amigo", "DIA DO AMIGO"),
    ("26/07", "C", "Dia dos Avós", "DIA DOS AVOS"),
    ("11/08", "C", "Dia do Estudante", "DIA DO ESTUDANTE"),
    ("22/08", "C", "Dia do Folclore", "DIA DO FOLCLORE"),
    ("07/09", "F", "Independência do Brasil", "INDEPENDENCIA"),
    ("21/09", "C", "Dia da Árvore", "DIA DA ARVORE"),
    ("01/10", "C", "Dia Internacional do Café", "DIA DO CAFE"),
    ("12/10", "F", "Nossa Senhora Aparecida e Dia das Crianças", "DIA DAS CRIANCAS"),
    ("15/10", "C", "Dia do Professor", "DIA DO PROFESSOR"),
    ("31/10", "C", "Halloween / Dia do Saci", "HALLOWEEN"),
    ("02/11", "F", "Finados", "FINADOS"),
    ("15/11", "F", "Proclamação da República", "PROCLAMACAO REPUBLICA"),
    ("20/11", "F", "Consciência Negra", "CONSCIENCIA NEGRA"),
    ("24/12", "C", "Véspera de Natal", "VESPERA DE NATAL"),
    ("25/12", "F", "Natal", "NATAL"),
    ("31/12", "C", "Réveillon", "REVEILLON"),
    ("Páscoa − 48 e − 47", "F", "Carnaval (segunda e terça)", "CARNAVAL"),
    ("Páscoa − 46", "C", "Quarta-feira de Cinzas", "QUARTA DE CINZAS"),
    ("Páscoa − 2", "F", "Sexta-feira Santa", "SEXTA-FEIRA SANTA"),
    ("Páscoa", "C", "Páscoa", "PASCOA"),
    ("Páscoa + 60", "F", "Corpus Christi (feriado em SP capital)", "CORPUS CHRISTI"),
    ("2º domingo de maio", "C", "Dia das Mães", "DIA DAS MAES"),
    ("2º domingo de agosto", "C", "Dia dos Pais", "DIA DOS PAIS"),
]
rows = "\n".join(
    f"<tr><td>{H.escape(d)}</td><td>{'Feriado' if k == 'F' else 'Comemorativa'}</td><td>{H.escape(n)}</td><td><code>{H.escape(t)}</code></td></tr>"
    for d, k, n, t in DATES)

page = r"""<!doctype html>
<html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Telas simples · opção B revisada</title>
<style>
body{margin:0;background:#111;color:#e8e6f0;font:15px/1.5 system-ui,sans-serif;padding:24px}
h1{font-size:20px;margin:0 0 6px}h2{font-size:16px;margin:28px 0 4px;color:#dedaf6}
p{max-width:920px;color:#a9a7b8;margin:4px 0 14px}b{color:#e8e6f0}
.row{display:flex;gap:22px;flex-wrap:wrap}
.cell{display:flex;flex-direction:column;gap:6px}.cell span{font-size:13px;color:#a9a7b8}
.scr{position:relative;width:480px;height:480px;border-radius:14px;overflow:hidden;box-shadow:0 0 0 10px #222,0 0 0 11px #333}
.scr canvas{width:100%;height:100%;image-rendering:pixelated;display:block}
.scr img{position:absolute;image-rendering:pixelated}
@media (max-width:1100px){.scr{width:360px;height:360px}}
table{border-collapse:collapse;font-size:13px;max-width:920px}td{border-top:1px solid #2a2a30;padding:5px 12px 5px 0;color:#c9c7d6;vertical-align:top}
td:first-child{white-space:nowrap;color:#e8e6f0}code{color:#18ce73}
</style></head><body>
<h1>Telas simples: opção B revisada</h1>
<p>Desenhado com a fonte do próprio relógio (5×7 pixels), em 240×240, ampliado 2×. O que você vê aqui é o que vai para a tela.</p>
<p><b>Mudanças:</b> o Pokémon agora aparece em <b>2× (128×128)</b>: cada pixel vira um quadrado 2×2, sem borrar, e usa a mesma memória de antes. Ele fica no canto de baixo à direita, no mesmo lugar em todas as páginas. A coluna da esquerda mostra o <b>nível</b> e a barra de XP dele em todas as páginas. A data especial do dia aparece numa etiqueta: cheia se for feriado, só contorno se for data comemorativa (quebra em duas linhas quando é longa, como DIA DA FELICIDADE).</p>
<div class="row" id="B"></div>

<h2>Datas da etiqueta (confira se quer tirar ou incluir alguma)</h2>
<p>Calculadas no próprio relógio, sem internet. Os feriados de São Paulo (aniversário da cidade, 9 de julho e Corpus Christi) entram porque o relógio está configurado para São Paulo.</p>
<table><tbody>__ROWS__</tbody></table>

<script>
const FONT=__FONT__;
const C={b:"#000",w:"#fff",lav:"#dedaf6",acc:"#18ce73",gry:"#6f6d7b",sep:"#28282c",trk:"#20244a"};
function ch(ctx,x,y,c,col,s){const i=c.charCodeAt(0)*5;ctx.fillStyle=col;for(let k=0;k<5;k++){let l=FONT[i+k];for(let r=0;r<8;r++){if(l&1)ctx.fillRect(x+k*s,y+r*s,s,s);l>>=1;}}}
function t(ctx,x,y,str,col,s=1,d="L"){const w=str.length*6*s;if(d==="C")x-=Math.floor(w/2);if(d==="R")x-=w;for(let k=0;k<str.length;k++)ch(ctx,x+k*6*s,y,str[k],col,s);return w;}
function deg(ctx,x,y,r,col){ctx.strokeStyle=col;ctx.lineWidth=2;ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.stroke();}
function wrap(s,max){const out=[];let line="";for(const w of s.split(" ")){if((line+" "+w).trim().length>max){out.push(line.trim());line=w;}else line+=" "+w;}if(line.trim())out.push(line.trim());return out;}
// etiqueta na coluna da esquerda (até 15 letras por linha)
function tag(ctx,x,y,str,filled){const lines=wrap(str,15);const w=Math.max(...lines.map(l=>l.length))*6+8,h=lines.length*10+4;
  if(filled){ctx.fillStyle=C.acc;ctx.fillRect(x,y,w,h);}else{ctx.strokeStyle=C.acc;ctx.lineWidth=1;ctx.strokeRect(x+.5,y+.5,w-1,h-1);}
  lines.forEach((l,i)=>t(ctx,x+4,y+3+i*10,l,filled?C.b:C.acc));}
function bar(ctx,x,y,w,h,f){ctx.fillStyle=C.trk;ctx.fillRect(x,y,w,h);ctx.fillStyle=C.acc;ctx.fillRect(x,y,Math.round(w*f),h);}
function dots(ctx,cur){for(let i=0;i<3;i++){ctx.fillStyle=i===cur?C.lav:C.sep;ctx.fillRect(10+i*8,228,4,4);}}
// bloco do Pokémon (coluna da esquerda, embaixo): nome, nível e XP
function lv(ctx,{name,lv,xp,wild}){
  t(ctx,10,172,name,wild?C.acc:C.lav);
  t(ctx,10,184,"LV "+lv,C.w,2);
  if(wild)t(ctx,10,204,"SELVAGEM!",C.acc);else bar(ctx,10,204,92,3,xp);
}
const GIF={spoink:"__SPOINK__",phantump:"__PHANTUMP__"};
const MON={name:"SPOINK",lv:12,xp:.6};
function screen(parent,label,draw,gifName){
  const cell=document.createElement("div");cell.className="cell";
  const sc=document.createElement("div");sc.className="scr";
  const cv=document.createElement("canvas");cv.width=240;cv.height=240;sc.appendChild(cv);
  const ctx=cv.getContext("2d");ctx.fillStyle=C.b;ctx.fillRect(0,0,240,240);draw(ctx);
  const im=document.createElement("img");im.src=GIF[gifName];im.alt="";
  // Pokémon 2x: 128x128 em (108,92)
  Object.assign(im.style,{left:"calc(108/240*100%)",top:"calc(92/240*100%)",width:"calc(128/240*100%)",height:"calc(128/240*100%)"});
  sc.appendChild(im);
  const sp=document.createElement("span");sp.textContent=label;cell.append(sc,sp);parent.appendChild(cell);
}
function hora(ctx,{h,wd,d,m,y,tg,filled},mon=MON){
  t(ctx,10,18,h,C.w,6);
  t(ctx,10,78,wd,C.lav);
  t(ctx,10,92,d+" ",C.w,2);t(ctx,10+3*12,92,m,C.acc,2);
  t(ctx,10,112,y,C.gry);
  if(tg)tag(ctx,10,128,tg,filled);
  lv(ctx,mon);dots(ctx,0);
}
const B=document.getElementById("B");
screen(B,"Hora · dia comum",ctx=>hora(ctx,{h:"14:32",wd:"TERCA-FEIRA",d:"01",m:"DEZ",y:"2026"}),"spoink");
screen(B,"Hora · data comemorativa",ctx=>hora(ctx,{h:"10:47",wd:"SABADO",d:"20",m:"MAR",y:"2027",tg:"DIA DA FELICIDADE",filled:false}),"spoink");
screen(B,"Hora · feriado",ctx=>hora(ctx,{h:"09:05",wd:"SEXTA-FEIRA",d:"25",m:"DEZ",y:"2026",tg:"NATAL",filled:true}),"spoink");
screen(B,"Clima",ctx=>{
  t(ctx,10,18,"24",C.w,6);deg(ctx,10+72+6,25,5,C.w);t(ctx,10+72+14,18,"C",C.w,6);
  t(ctx,10,78,"CHUVA",C.acc,2);
  t(ctx,10,100,"MIN 19 MAX 26",C.lav);
  t(ctx,10,112,"CHUVA HOJE 54%",C.w);
  t(ctx,10,124,"AMANHA 29 C",C.gry);
  lv(ctx,MON);dots(ctx,1);
},"spoink");
screen(B,"Tarefas",ctx=>{
  t(ctx,10,18,"TAREFA 3 DE 11",C.lav);
  wrap("LIGAR PRO BANCO SOBRE O CARTAO",18).slice(0,3).forEach((l,i)=>t(ctx,10,32+i*18,l,C.w,2));
  tag(ctx,10,96,"URGENTE",true);
  lv(ctx,MON);dots(ctx,2);
},"spoink");
screen(B,"Pokémon selvagem por perto",ctx=>{
  hora(ctx,{h:"14:32",wd:"TERCA-FEIRA",d:"01",m:"DEZ",y:"2026"},{name:"PHANTUMP",lv:6,wild:true});
  t(ctx,10,140,"CAPTURE NO",C.acc);t(ctx,10,150,"PAINEL",C.acc);
},"phantump");
</script>
</body></html>
"""
page = (page.replace("__FONT__", "[" + ",".join(map(str, font)) + "]").replace("__ROWS__", rows)
            .replace("__SPOINK__", gif("spoink")).replace("__PHANTUMP__", gif("phantump")))
out = ROOT / "design/telas-simples.html"
out.write_text(page, encoding="utf-8")
print(out, len(page))
