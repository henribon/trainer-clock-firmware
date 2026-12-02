# Apple Watch → Notion → XP no relógio

Passo a passo para que **cada treino do Apple Watch** vire XP para os Pokémon, sozinho.

**Como funciona:** você termina um treino no Watch → o iPhone roda uma automação → ela cria uma linha na base **Atividades** do Notion → o relógio lê a cada 5 minutos, dá o XP e marca "Contado".

O Watch não fala direto com o Notion: a Apple só permite isso pelo app **Atalhos** do iPhone. O iPhone precisa estar com internet (Wi-Fi ou 4G) quando o treino terminar.

---

## Parte 1: criar a automação de um tipo de treino

Faça isto **uma vez para cada tipo de treino** (a lista com os textos prontos está na Parte 2).

1. Abra o app **Atalhos** no iPhone.
2. Toque na aba **Automação** (embaixo).
3. Toque em **+** (ou **Nova Automação**).
4. Role a lista e toque em **Treino do Apple Watch**.
5. Marque **Termina** (desmarque "Inicia", se estiver marcado).
6. Em **Treino**, escolha o tipo (ex.: **Força Tradicional**).
7. Marque **Executar Imediatamente** e desligue **Notificar ao Executar**, se quiser silencioso.
8. Toque em **Seguinte** → **Nova Automação em Branco**.

### Ação 1: Texto
9. Em **Buscar Ações**, digite `texto` e toque em **Texto**.
10. Toque dentro da caixa e **cole o texto do tipo de treino** (Parte 2).

### Ação 2: Obter Conteúdo do URL
11. Em **Buscar Ações**, digite `url` e toque em **Obter Conteúdo do URL**.
12. Se aparecer **"Texto"** no lugar do endereço, toque nele e apague. Escreva:

```
https://api.notion.com/v1/pages
```

13. Toque na setinha **( > )** da ação para abrir as opções.
14. **Método:** troque **GET** por **POST**.
15. **Cabeçalhos:** toque em **Adicionar novo cabeçalho** três vezes:

| Chave | Texto |
|---|---|
| `Authorization` | `Bearer ` + seu token do Notion (com espaço depois de Bearer) |
| `Notion-Version` | `2025-09-03` |
| `Content-Type` | `application/json` |

16. **Pedir Corpo:** troque **JSON** por **Arquivo**. Toque no campo **Arquivo** e escolha a variável **Texto**.
17. Toque em **OK** (canto de cima) para salvar.

**Atalho:** você pode copiar as ações do "acad counter", que já funciona. Abra ele, toque e segure a primeira ação → **Selecionar** → marque as duas → **Copiar**. Depois cole na automação e só troque o texto.

---

## Parte 2: os textos de cada tipo

### 1. Academia
- Treino no Apple Watch: **Força Tradicional (musculação)**
- Texto para colar:

```json
{"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Academia"}}]},"Tipo":{"select":{"name":"Academia"}},"Minutos":{"number":60},"Origem":{"select":{"name":"Apple Watch"}}}}
```

### 2. Corrida
- Treino no Apple Watch: **Corrida (ao ar livre ou esteira)**
- Texto para colar:

```json
{"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Corrida"}}]},"Tipo":{"select":{"name":"Corrida"}},"Minutos":{"number":30},"Origem":{"select":{"name":"Apple Watch"}}}}
```

### 3. Natação
- Treino no Apple Watch: **Natação (piscina ou águas abertas)**
- Texto para colar:

```json
{"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Natação"}}]},"Tipo":{"select":{"name":"Natação"}},"Minutos":{"number":45},"Origem":{"select":{"name":"Apple Watch"}}}}
```

### 4. Caminhada
- Treino no Apple Watch: **Caminhada (ao ar livre ou esteira)**
- Texto para colar:

```json
{"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Caminhada"}}]},"Tipo":{"select":{"name":"Caminhada"}},"Minutos":{"number":40},"Origem":{"select":{"name":"Apple Watch"}}}}
```

### 5. Esporte
- Treino no Apple Watch: **Tênis, Futebol, Basquete, etc.**
- Texto para colar:

```json
{"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Esporte"}}]},"Tipo":{"select":{"name":"Esporte"}},"Minutos":{"number":60},"Origem":{"select":{"name":"Apple Watch"}}}}
```

Para mudar os minutos, troque o número depois de `"number":`.
Os nomes `Academia`, `Corrida`, `Natação`, `Caminhada` e `Esporte` precisam ficar **exatamente assim**, com acento: são as opções da base no Notion.

---

## Parte 3: testar

1. Abra a automação que você criou e toque em **▶** (ou faça um treino curto de 1 minuto no Watch e finalize).
2. Abra a base **Atividades** no Notion: deve aparecer uma linha nova com **Origem = Apple Watch**.
3. Em até 5 minutos (com o relógio ligado no Wi-Fi de casa e na versão 1.2.0), a linha fica com **Contado** marcado e o **XP** preenchido, e a tela do relógio mostra o aviso.

---

## XP que cada treino dá

- Todo o time ganha **1 XP a cada 2 minutos** (máximo 60).
- Bônus de **+10** para quem é do tipo ligado ao treino:

| Atividade | Bônus para |
|---|---|
| Academia | Normal e Fogo |
| Corrida | Fogo e Elétrico |
| Esporte | Elétrico e Psíquico |
| Natação | Água e Gelo |
| Caminhada | Planta e Fantasma |

---

## Opcional: usar a duração real do treino

Os minutos acima são fixos. Para usar o tempo real, na automação, **antes** da ação Texto:

1. Adicione **Encontrar Amostras de Saúde**: tipo **Minutos de Exercício**, filtro **Data de Início está na última 1 hora**.
2. Adicione **Calcular Estatísticas**: **Soma** das amostras.
3. Adicione **Arredondar Número**.
4. No texto, apague o número dos minutos e insira a variável **Número Arredondado** no lugar.

Na primeira vez, o iPhone pede permissão para ler o Saúde: permita **Minutos de Exercício**. Os nomes dessas ações podem variar com a versão do iOS.

---

## Passos do dia

Além dos treinos, o relógio converte os **passos do dia** em XP: 500 passos = +1 XP para o time todo (até 20.000 passos). Ao chegar em 10.000: +1 Pokébola, +10 XP para Planta e Fantasma e 50% de chance de encontro. O passo a passo da automação está no **Atalho 5** de `ATALHOS-IPHONE.md`. Rodar mais de uma vez no dia não dá XP em dobro.

---

## Cuidados

- **Não use também a automação das 21:30** (resumo do dia): o mesmo treino contaria duas vezes. Os passos (Atalho 5) são outro tipo e não conflitam.
- Os botões manuais (como o "acad counter") são para atividades **sem o Watch no pulso**.
- Se você renovar o token do Notion, troque em todos os atalhos e automações (cabeçalho Authorization) e no painel do relógio.
