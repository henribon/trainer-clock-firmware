# Atalhos do iPhone para dar XP aos Pokémon

Os atalhos 1, 2 e 4 escrevem na base **Atividades** do Notion. O relógio confere essa base a cada 5 minutos, dá o XP e marca a linha como "Contado". Funcionam de qualquer lugar (4G, academia); o relógio pega quando estiver ligado na rede de casa.

Você vai precisar do **token do Notion** (o mesmo que está no relógio). Ele fica guardado só no atalho do seu iPhone.

Os nomes das ações podem mudar um pouco conforme a versão do iOS.

---

## Atalho 1: botão "Treino" (manual)

App **Atalhos** → **+** → dê o nome **Treino**. Adicione as ações nesta ordem:

1. **Escolher da Lista**
   Lista: `Academia`, `Corrida`, `Esporte`, `Natação`, `Caminhada`, `Outro` (escreva exatamente assim, com acento).
2. **Pedir Entrada**
   Tipo: Número. Pergunta: "Quantos minutos?". Padrão: `60`.
3. **Data Atual**, depois **Formatar Data**
   Formato: Personalizado → `yyyy-MM-dd`.
4. **Texto**, com este conteúdo. Onde está entre colchetes, toque e insira a variável correspondente:
   - `[Item Escolhido]`: resultado da ação 1
   - `[Entrada Fornecida]`: resultado da ação 2
   - `[Data Formatada]`: resultado da ação 3

   ```json
   {"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"[Item Escolhido]"}}]},"Tipo":{"select":{"name":"[Item Escolhido]"}},"Minutos":{"number":[Entrada Fornecida]},"Data":{"date":{"start":"[Data Formatada]"}},"Origem":{"select":{"name":"Atalho"}}}}
   ```

5. **Obter Conteúdo do URL**
   - URL: `https://api.notion.com/v1/pages`
   - Método: **POST**
   - Cabeçalhos:
     - `Authorization` = `Bearer SEU_TOKEN_DO_NOTION`
     - `Notion-Version` = `2025-09-03`
     - `Content-Type` = `application/json`
   - Corpo da Solicitação: **Arquivo** → escolha a variável **Texto** (da ação 4).
6. **Mostrar Notificação**: "Treino registrado! O XP chega no relógio em até 5 minutos."

Para ficar a um toque: no atalho, **Compartilhar → Adicionar à Tela de Início**.

---

## Atalho 2: Apple Watch automático (resumo do dia)

Todo dia à noite, soma os **minutos de exercício** do Apple Watch e registra como "Exercício do dia". Cada 2 minutos viram 1 XP, até 60.

App **Atalhos** → aba **Automação** → **+** → **Hora do Dia** → 21:30, **Diariamente** → **Executar Imediatamente**. Ações:

1. **Encontrar Amostras de Saúde**
   - Tipo: **Minutos de Exercício**
   - Filtro: Data de Início **é hoje**
2. **Calcular Estatísticas**: **Soma** das amostras da ação 1.
3. **Arredondar Número**: resultado da ação 2.
4. **Se** resultado da ação 3 **é maior que** `0`:
   - **Data Atual** → **Formatar Data** (`yyyy-MM-dd`)
   - **Texto**:

     ```json
     {"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Exercício do dia"}}]},"Tipo":{"select":{"name":"Exercício do dia"}},"Minutos":{"number":[Número Arredondado]},"Data":{"date":{"start":"[Data Formatada]"}},"Origem":{"select":{"name":"Apple Watch"}}}}
     ```

   - **Obter Conteúdo do URL**: igual ao passo 5 do Atalho 1.
5. **Fim do Se**

Na primeira vez, o iPhone pede permissão para o atalho ler os dados do Saúde: permita **Minutos de Exercício**.

**Para não contar duas vezes:** os treinos que o Apple Watch registra já entram no resumo do dia. Use o botão "Treino" só para atividades sem o relógio no pulso.

---

## Atalho 3: Modo Foco do iPhone liga o foco do relógio

Quando você ativa um Modo Foco no iPhone (por exemplo, "Trabalho"), o relógio começa uma batalha de foco. Ao desativar, ela termina: **se ainda faltar tempo, conta como desistência** e o Pokémon desmaia (sem XP; a sequência de dias não zera). Se o foco já tinha terminado, desativar não faz nada.

Diferente dos outros atalhos, este fala **direto com o relógio**, sem passar pelo Notion. Só funciona com o iPhone **na mesma rede Wi-Fi do relógio**.

Antes de começar:

- **IP fixo do relógio:** no roteador, reserve o IP que aparece no rodapé da tela (reserva de DHCP). Assim o endereço não muda.
- **Senha do painel:** o atalho entra como usuário `admin`, com a senha que você definiu no painel.

### Automação "ao ativar"

App **Atalhos** → aba **Automação** → **+** → **Foco** → escolha o modo → marque **Ao Ativar** → **Executar Imediatamente**. Ações:

1. **Texto**: `admin:SUA-SENHA-DO-PAINEL`
2. **Codificar** (Base64) o resultado da ação 1.
3. **Obter Conteúdo do URL**
   - URL: `http://IP-DO-RELOGIO/api/focus/start`
   - Método: **POST**
   - Cabeçalhos:
     - `X-Relogio`: `1`
     - `Authorization`: `Basic ` seguido do resultado da ação 2 (com um espaço depois de Basic)
   - Corpo da Solicitação: **Formulário**, campo `min` com o número de minutos (ex.: `25`, entre 5 e 120)

### Automação "ao desativar"

Mesmo caminho, marcando **Ao Desativar**. As ações são iguais, mudando só a URL para `http://IP-DO-RELOGIO/api/focus/stop` e sem corpo.

A senha fica guardada só nas automações do seu iPhone. Se trocar a senha do painel, atualize a ação 1 nas duas automações.

---

## Atalho 4: ao terminar um treino no Apple Watch (com a duração real)

Quando você encerra um treino no Apple Watch, registra a atividade com os **minutos que você treinou de verdade**, lidos do app Saúde. Funciona de qualquer lugar, como os atalhos 1 e 2.

A automação de treino não entrega a duração para o atalho. Por isso ele soma os **minutos de exercício das últimas 3 horas**: logo depois do treino, isso é praticamente o tempo ativo dele.

App **Atalhos** → aba **Automação** → **+** → **Exercício com Apple Watch** → Tipo de Exercício: **Qualquer Exercício** (ou um tipo só) → marque **Está Terminado** → **Executar Imediatamente**. Ações:

1. **Esperar**: `60` segundos. O Apple Watch leva alguns instantes para passar os últimos minutos ao iPhone; sem a espera, pode faltar um pedaço do treino.
2. **Encontrar Amostras de Saúde**
   - Tipo: **Minutos de Exercício**
   - Filtro: **Data de Início** · **está nos últimos** · `3` **horas**
3. **Calcular Estatísticas**: **Soma** das amostras da ação 2.
4. **Arredondar Número**: resultado da ação 3.
5. **Data Atual**, depois **Formatar Data**
   Formato: Personalizado → `yyyy-MM-dd`.
6. **Texto**, com este conteúdo. Onde está entre colchetes, toque e insira a variável correspondente:
   - `[Número Arredondado]`: resultado da ação 4
   - `[Data Formatada]`: resultado da ação 5

   ```json
   {"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Academia"}}]},"Tipo":{"select":{"name":"Academia"}},"Minutos":{"number":[Número Arredondado]},"Data":{"date":{"start":"[Data Formatada]"}},"Origem":{"select":{"name":"Apple Watch"}}}}
   ```

7. **Obter Conteúdo do URL**: igual ao passo 5 do Atalho 1. Toque na setinha **›** da ação para abrir as opções: recolhida, ela faz um pedido sem método, cabeçalhos e corpo, e o Notion recusa.
   - Método: **POST**
   - Cabeçalhos: `Authorization` = `Bearer SEU_TOKEN_DO_NOTION`, `Notion-Version` = `2025-09-03`, `Content-Type` = `application/json`
   - Corpo da Solicitação: **Arquivo** → variável **Texto** (da ação 6)

**Tipo da atividade:** com "Qualquer Exercício", todo treino entra como **Academia** (bônus para Normal e Fogo). Para separar, crie uma automação por tipo de exercício e troque `Academia` no texto (nos dois lugares) por `Corrida`, `Natação`, `Caminhada` ou `Esporte`, escritos exatamente assim.

**Não use junto com o Atalho 2:** o resumo do dia soma o dia inteiro e contaria o mesmo treino de novo. Fique com um dos dois; este é o mais preciso para treinos.

### Se não aparecer nada no Notion

Coloque no fim do atalho a ação **Mostrar Resultado** com o conteúdo do URL e rode pelo **▶**:

- Se a resposta começar com `{"object":"page"`, deu certo. Tire o "Mostrar Resultado" depois.
- **"API token is invalid":** token errado ou faltou o `Bearer ` com espaço.
- **object_not_found:** a integração do token não tem acesso à base. No Notion, abra a base Atividades → **⋯ → Conexões** → adicione a integração.
- **"body failed validation":** confira o texto (variáveis no lugar certo) e o cabeçalho `Notion-Version`.

**XP:** 1 a cada 2 minutos (60 minutos = 30 XP para todo o time, no máximo 60), mais 10 para quem é do tipo ligado à atividade. O relógio conta em até 5 minutos e marca a linha como "Contado", com o XP dado.

---

## Atalho 5: passos do dia (Apple Watch)

Algumas vezes por dia, o iPhone lê os **passos de hoje** no app Saúde e registra o total na base Atividades (Tipo = **Passos**). O relógio paga só a diferença desde a última vez: **500 passos = +1 XP para o time todo**, até 20.000 passos por dia (no máximo 40 XP). Se uma execução falhar, a próxima recupera tudo.

Ao bater **10.000 passos** no dia: +1 Pokébola, +10 XP para Planta e Fantasma (o mesmo bônus da Caminhada) e 50% de chance de um Pokémon selvagem aparecer.

App **Atalhos** → aba **Automação** → **+** → **Hora do Dia** → crie **três automações iguais** (por exemplo 12:00, 18:00 e 22:30), **Diariamente** → **Executar Imediatamente**. Ações:

1. **Encontrar Amostras de Saúde**
   - Tipo: **Passos**
   - Filtros: **Data de Início** · **é hoje**, e **Fonte** · **é** · seu **Apple Watch**. O filtro de fonte evita somar os passos do iPhone e do Watch juntos (o Saúde mostra sem duplicar, mas o Atalhos soma tudo). Na primeira vez, confira o número com o do app Saúde.
2. **Calcular Estatísticas**: **Soma** das amostras da ação 1.
3. **Arredondar Número**: resultado da ação 2.
4. **Se**: **Número Arredondado** · **é maior que** · `0`. Dentro do Se:
   1. **Data Atual**, depois **Formatar Data**: Personalizado → `yyyy-MM-dd`.
   2. **Texto**, com este conteúdo. Onde está entre colchetes, toque e insira a variável:
      - `[Número Arredondado]`: resultado da ação 3
      - `[Data Formatada]`: resultado do passo anterior

      ```json
      {"parent":{"type":"data_source_id","data_source_id":"429e6c68-1b68-8102-9d94-000b06977241"},"properties":{"Atividade":{"title":[{"text":{"content":"Passos"}}]},"Tipo":{"select":{"name":"Passos"}},"Passos":{"number":[Número Arredondado]},"Data":{"date":{"start":"[Data Formatada]"}},"Origem":{"select":{"name":"Apple Watch"}}}}
      ```

   3. **Obter Conteúdo do URL**: igual ao passo 5 do Atalho 1 (POST, os 3 cabeçalhos, Corpo da Solicitação = **Arquivo** → variável **Texto**).
5. **Fim do Se**.

**Avisos:**

- Com o iPhone **bloqueado**, o Saúde não libera os dados e a execução falha sem aviso. Tudo bem: a próxima recupera o total do dia.
- Rodar várias vezes no mesmo dia **não dá XP em dobro**: o relógio guarda quantos passos já pagou.
- Passos não conflitam com os Atalhos 2 e 4 (são outro tipo de atividade).
- A base Atividades precisa da coluna **Passos** (número) e da opção **Passos** em **Tipo**.

**Para testar:** rode a automação à mão com 3.000 passos (+6 XP); de novo com 3.200 (0 XP); com 10.100 (+14 XP, +1 Pokébola e o aviso de meta). No dia seguinte a contagem recomeça.

---

## Conferir

Rode o Atalho 1 uma vez. Em segundos aparece uma linha nova na base **Atividades** do Notion, com "Contado" desmarcado. Em até 5 minutos o relógio mostra o aviso de XP e a linha fica marcada.
