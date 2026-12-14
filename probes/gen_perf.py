# Erzeugt scripts/perf.fl (20000 Zeilen) fuer den Parser-O(n^2)-Test
n = 20000
open('scripts/perf.fl', 'w').write('let a = 0;\n' + ''.join('a = a + %d\n' % i for i in range(n)))
