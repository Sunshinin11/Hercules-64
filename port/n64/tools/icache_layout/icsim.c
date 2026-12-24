// Simulador do cache de instrucoes do VR4300 (16 KB, mapeamento direto, linhas de 32 bytes) sobre um traco do ares-64,
// para uma ordem de secoes .text dada, e busca (recozimento simulado) da ordem que minimiza as recargas.
//   icsim BASE                            -> recargas com a lista atual (BASE.hot)
//   icsim BASE eval LISTA                 -> recargas com outra lista
//   icsim BASE opt SEGUNDOS SEMENTE [full] -> procura e grava BASE.best ("full": todas as secoes executadas entram na lista)
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>

static uint32_t N, *sz, *al, *oldaddr; static uint8_t *mov, *img; static uint32_t NI, ibase[16];
static uint32_t M, *rs, *r0, *r1;
static uint32_t *base;
static int bootIdx = -1;  // (a ultima secao)

static void *rd(const char *p, size_t *n)
{
	FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
	fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
	void *b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(1); fclose(f); return b;
}

// ordem por imagem: H (lista quente, so as secoes da imagem), .boot (so no exe), depois o resto na ordem padrao
static int *inH;
static void layout(const int *H, int nh)
{
	for (uint32_t k = 0; k < NI; k++)
	{
		uint32_t cur = ibase[k];
		if (bootIdx >= 0 && img[bootIdx] == k) { base[bootIdx] = cur; cur += sz[bootIdx]; cur = (cur + 15) & ~15u; }   // .boot vem antes da lista (como no .map)
		for (int j = 0; j < nh; j++) { int s = H[j]; if (img[s] != k) continue; uint32_t a = al[s] ? al[s] : 1; cur = (cur + a - 1) / a * a; base[s] = cur; cur += sz[s]; }
		for (uint32_t s = 0; s < N; s++)
		{
			if (img[s] != k || inH[s] || (int)s == bootIdx) continue;
			uint32_t a = al[s] ? al[s] : 1; cur = (cur + a - 1) / a * a; base[s] = cur; cur += sz[s];
		}
	}
}
static uint32_t tags[512];
static uint64_t *secmiss;
static uint64_t simulate(void)
{
	memset(tags, 0xff, sizeof(tags));
	uint64_t miss = 0;
	for (uint32_t i = 0; i < M; i++)
	{
		uint32_t a0, a1;
		if (rs[i] == 0xffffffffu) { a0 = r0[i]; a1 = r1[i]; }
		else { a0 = base[rs[i]] + r0[i]; a1 = base[rs[i]] + r1[i]; }
		for (uint32_t l = a0 >> 5, e = (a1 - 1) >> 5; l <= e; l++)
		{
			uint32_t *t = &tags[l & 511];
			if (*t != l) { *t = l; miss++; if (secmiss && rs[i] != 0xffffffffu) secmiss[rs[i]]++; }
		}
	}
	return miss;
}
static uint64_t eval(const int *H, int nh)
{
	for (int k = 0; k < nh; k++) inH[H[k]] = 1;
	layout(H, nh);
	uint64_t m = simulate();
	for (int k = 0; k < nh; k++) inH[H[k]] = 0;
	return m;
}

int main(int argc, char **argv)
{
	char p[512]; size_t n;
	snprintf(p, sizeof p, "%s.secs", argv[1]);
	uint8_t *b = rd(p, &n); N = *(uint32_t *)b;
	sz = malloc(N * 4); al = malloc(N * 4); oldaddr = malloc(N * 4); mov = malloc(N); img = malloc(N); base = calloc(N, 4); inH = calloc(N, sizeof(int));
	for (uint32_t i = 0; i < N; i++) { uint8_t *q = b + 4 + i * 14; memcpy(&sz[i], q, 4); memcpy(&al[i], q + 4, 4); memcpy(&oldaddr[i], q + 8, 4); mov[i] = q[12]; img[i] = q[13]; }
	snprintf(p, sizeof p, "%s.imgs", argv[1]);
	{ uint8_t *bb = rd(p, &n); NI = *(uint32_t *)bb; for (uint32_t k = 0; k < NI; k++) memcpy(&ibase[k], bb + 4 + k * 4, 4); }
	snprintf(p, sizeof p, "%s.names", argv[1]);
	{ FILE *f = fopen(p, "r"); char l[1024]; for (uint32_t i = 0; fgets(l, sizeof l, f); i++) if (!strcmp(l, "0\t.boot\n")) bootIdx = i; fclose(f); }
	snprintf(p, sizeof p, "%s.runs", argv[1]);
	b = rd(p, &n); M = *(uint32_t *)b; rs = malloc(M * 4); r0 = malloc(M * 4); r1 = malloc(M * 4);
	for (uint32_t i = 0; i < M; i++) { memcpy(&rs[i], b + 4 + i * 12, 4); memcpy(&r0[i], b + 8 + i * 12, 4); memcpy(&r1[i], b + 12 + i * 12, 4); }
	snprintf(p, sizeof p, "%s.hot", argv[1]);
	if (argc >= 4 && !strcmp(argv[2], "eval")) snprintf(p, sizeof p, "%s", argv[3]);
	int *H = malloc(N * sizeof(int)), nh = 0;
	{ FILE *f = fopen(p, "r"); int x; while (fscanf(f, "%d", &x) == 1) H[nh++] = x; fclose(f); }
	// checagem: com a lista atual, os enderecos do modelo batem com os do .map?
	for (int k = 0; k < nh; k++) inH[H[k]] = 1;
	layout(H, nh);
	int bad = 0; for (uint32_t s = 0; s < N; s++) if ((int)s != bootIdx && sz[s] && base[s] != oldaddr[s]) { if (bad < 3) fprintf(stderr, "diverge %u %x %x\n", s, base[s], oldaddr[s]); bad++; }
	for (int k = 0; k < nh; k++) inH[H[k]] = 0;
	uint64_t m0 = eval(H, nh);
	printf("secoes %u  trechos %u  quentes %d  enderecos divergentes %d  recargas %llu\n", N, M, nh, bad, (unsigned long long)m0);
	if (argc >= 4 && !strcmp(argv[2], "rep"))
	{   // relatorio: recargas por secao com a lista dada (arquivo .best)
		FILE *f = fopen(argv[3], "r"); int x, nrep = 0; int *R = malloc(N * sizeof(int)); while (fscanf(f, "%d", &x) == 1) R[nrep++] = x; fclose(f);
		for (int k = 0; k < nrep; k++) inH[R[k]] = 1;
		layout(R, nrep); secmiss = calloc(N, 8); uint64_t m = simulate();
		char **nm = calloc(N, sizeof(char *)); { snprintf(p, sizeof p, "%s.names", argv[1]); FILE *g = fopen(p, "r"); char l[1024]; for (uint32_t i = 0; fgets(l, sizeof l, g); i++) { l[strcspn(l, "\n")] = 0; nm[i] = strdup(l); } fclose(g); }
		printf("total %llu\n", (unsigned long long)m);
		for (int t = 0; t < 40; t++) { uint32_t b = 0; for (uint32_t i = 0; i < N; i++) if (secmiss[i] > secmiss[b]) b = i; if (!secmiss[b]) break; printf("%8llu  %6u B  %s\n", (unsigned long long)secmiss[b], sz[b], nm[b]); secmiss[b] = 0; }
		return 0;
	}
	if (argc < 3 || !strcmp(argv[2], "eval")) return 0;

	// candidatas: secoes moveis executadas no traco
	uint8_t *ex = calloc(N, 1); for (uint32_t i = 0; i < M; i++) if (rs[i] != 0xffffffffu) ex[rs[i]] = 1;
	int *cand = malloc(N * sizeof(int)), nc = 0; for (uint32_t s = 0; s < N; s++) if (mov[s] && ex[s]) cand[nc++] = s;
	double secs = atof(argv[3]); srand(atoi(argv[4]));
	int *cur = malloc(N * sizeof(int)), ncur = nh, *best = malloc(N * sizeof(int)), nbest = nh, *tr = malloc(N * sizeof(int));
	memcpy(cur, H, nh * sizeof(int)); memcpy(best, H, nh * sizeof(int));
	uint64_t mc = m0, mb = m0;
	uint8_t *isin = calloc(N, 1); for (int k = 0; k < nh; k++) isin[H[k]] = 1;
	// modo "full": toda secao executada entra na lista (na ordem padrao, depois da lista inicial) e a busca so reordena;
	// assim o codigo do quadro nao muda de endereco quando muda codigo fora dele
	const int full = argc > 5 && !strcmp(argv[5], "full");
	if (full)
	{
		for (int c = 0; c < nc; c++) if (!isin[cand[c]]) { cur[ncur++] = cand[c]; isin[cand[c]] = 1; }
		memcpy(best, cur, ncur * sizeof(int)); nbest = ncur;
		mc = mb = eval(cur, ncur);
		printf("full: %d secoes na lista, recargas %llu\n", ncur, (unsigned long long)mc);
	}
	clock_t t0 = clock(); long it = 0;
	double T0 = m0 * 0.002, T;
	while (1)
	{
		double el = (double)(clock() - t0) / CLOCKS_PER_SEC; if (el > secs) break;
		T = T0 * (1.0 - el / secs) + 1.0;
		memcpy(tr, cur, ncur * sizeof(int)); int nt = ncur, mv = full ? rand() % 2 : rand() % 4, added = -1, removed = -1;
		if (mv == 0 && nt > 1) { int a = rand() % nt, c = rand() % nt, x = tr[a]; tr[a] = tr[c]; tr[c] = x; }
		else if (mv == 1 && nt > 1) { int a = rand() % nt, c = rand() % nt, x = tr[a]; memmove(&tr[a], &tr[a + 1], (nt - a - 1) * sizeof(int)); nt--; if (c > nt) c = nt; memmove(&tr[c + 1], &tr[c], (nt - c) * sizeof(int)); tr[c] = x; nt++; }
		else if (mv == 2) { int s = cand[rand() % nc]; if (isin[s]) continue; int c = rand() % (nt + 1); memmove(&tr[c + 1], &tr[c], (nt - c) * sizeof(int)); tr[c] = s; nt++; added = s; }
		else if (nt > 1) { int a = rand() % nt; removed = tr[a]; memmove(&tr[a], &tr[a + 1], (nt - a - 1) * sizeof(int)); nt--; }
		else continue;
		uint64_t m = eval(tr, nt); it++;
		if (m <= mc || exp(-((double)m - (double)mc) / T) > (double)rand() / RAND_MAX)
		{
			memcpy(cur, tr, nt * sizeof(int)); ncur = nt; mc = m;
			if (added >= 0) isin[added] = 1; if (removed >= 0) isin[removed] = 0;
			if (m < mb) { mb = m; memcpy(best, tr, nt * sizeof(int)); nbest = nt; }
		}
	}
	printf("iteracoes %ld  melhor %llu (%.1f%%)  quentes %d\n", it, (unsigned long long)mb, 100.0 * mb / m0, nbest);
	snprintf(p, sizeof p, "%s.best", argv[1]);
	FILE *f = fopen(p, "w"); for (int k = 0; k < nbest; k++) fprintf(f, "%d ", best[k]); fprintf(f, "\n"); fclose(f);
	return 0;
}
