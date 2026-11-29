// Espelha o que o C serializa para exibir e comandar a sessão.
export type Slot = "AF1" | "AF2" | "RESULT";
export interface Node {
  id: number;
  label: string;
  origin: string;
  initial: boolean;
  final: boolean;
}
export interface Edge {
  id: number;
  from: number;
  to: number;
  symbol: string;
}
// A definição usa nomes para reimportação. Nós e arestas usam IDs para renderizar.
export interface Automaton {
  type: string;
  complete: boolean;
  nodes: Node[];
  edges: Edge[];
  definition: {
    alfabeto: string[];
    estados: string[];
    "estados-iniciais": string[];
    "estados-finais": string[];
    transicoes: string[][];
    descricao?: string;
  };
}
// O tipo do evento indica quais índices pertencem a cada snapshot.
export interface TraceEvent {
  kind: string;
  message: string;
  before: number[];
  after: number[];
  edges: number[];
  symbol: string;
  state: number;
  left: number;
  right: number;
  position: number;
  marked: boolean;
}
// As máquinas desta execução ficam junto dos eventos que referenciam seus IDs.
export interface Trace {
  operation: string;
  source1: Automaton;
  source2: Automaton | null;
  result: Automaton | null;
  events: TraceEvent[];
  word?: string;
  accepted?: boolean;
}
// O motor calcula a disponibilidade para cada combinação de operação e operandos.
export interface Availability {
  operation: string;
  label: string;
  source1: Slot;
  source2: Slot | "";
  enabled: boolean;
  reason: string;
}
export interface State {
  revision: number;
  slots: Record<Slot, Automaton | null>;
  restorable: { AF1: boolean; AF2: boolean };
  availability: Availability[];
  limits: Record<string, number>;
}
export interface BatchRow {
  line: number;
  word: string;
  valid: boolean;
  accepted?: boolean;
  error?: { message: string };
}
export interface Batch {
  rows: BatchRow[];
  total: number;
  accepted: number;
  rejected: number;
  invalid: number;
}
export interface Response {
  ok: boolean;
  state: State;
  trace: Trace | null;
  result?: Batch & { files?: { name: string; content: string }[] };
  error?: { code: string; message: string; path: string };
}
