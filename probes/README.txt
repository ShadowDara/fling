Probe-Skripte fuer die Fling-Fehleranalyse
- scripts/p_*.fl  Fehlerfaelle (Abstuerze, Parser, Laufzeit)
- scripts/s_*.fl  Gegenproben, die korrekt laufen sollen
- scripts/r1,r2   nullptr-Statement in Funktionskoerpern
- drv.cpp         Treiber: fling::runFile + Ausgabe von SyntaxError
- repl.cpp        REPL-Treiber (leere Zeile / EOF: printf '\n' | ./repl)
- gen_perf.py     erzeugt scripts/perf.fl (Parser O(n^2), ~12 s bei 20000 Zeilen)
Ausfuehren: ./run_all.sh /pfad/zum/fling-projekt
