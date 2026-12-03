// lwIP simulado: só a lista de conexões em TIME_WAIT que o firmware derruba.
#pragma once
struct tcp_pcb {
  struct tcp_pcb* next;
};
extern struct tcp_pcb* tcp_tw_pcbs;
void tcp_abort(struct tcp_pcb* pcb);
