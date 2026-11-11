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
  };
}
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
export interface Trace {
  operation: string;
  source1: Automaton;
  source2: Automaton | null;
  result: Automaton | null;
  events: TraceEvent[];
  word?: string;
  accepted?: boolean;
}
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
