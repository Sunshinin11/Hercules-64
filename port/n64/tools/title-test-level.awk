# Select a level through the normal new-game transition in diagnostic ROMs.
# That transition increments the level immediately before choosing the engine.
/\/\* 0x8003FCEC: 0xA0205048 \*\// {
    print "#ifdef HERC_TEST_LEVEL"
    print "    n64_mem_write_u8(cpu->gpr[1] + 20552, HERC_TEST_LEVEL - 1);"
    print "#else"
    print
    print "#endif"
    matched++
    next
}
{ print }
END {
    # The recompiler emits this block in both the full function and a fragment.
    if (matched != 2) {
        print "title-test-level: new-game level assignment changed" > "/dev/stderr"
        exit 1
    }
}
