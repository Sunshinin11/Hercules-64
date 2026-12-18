# Makefile auxiliar dos ciclos de teste (tools/ciclo.ps1): usa o Makefile do port e so
# troca a regra da lista da DragonFS, que gravava centenas de nomes por uma linha de
# comando do shell. $(file ...) grava a lista direto pelo make, sem shell.
include Makefile

$(BUILD_DIR)/herc-assets.list: FORCE
	@mkdir -p $(dir $@)
	$(file >$@.tmp)$(foreach f,$(DFS_MEDIA),$(file >>$@.tmp,$(f)))
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp
