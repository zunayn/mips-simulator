# Sum 3+2+1, store/load it, and demonstrate branches, jumps, and link writeback.
# Expected: $t0=0, $t1=6, $s0=6, $s1=0, $s2=65535, $s3=255.
# Memory word 0=6; $ra=0x00400028; final PC=0x0040003c; 18 instructions.
.text
.globl main
main:
    addi $t0, $zero, 3
    addi $t1, $zero, 0
loop:
    add  $t1, $t1, $t0
    addi $t0, $t0, -1
    bne  $t0, $zero, loop
    sw   $t1, 0($zero)
    lw   $s0, 0($zero)
    beq  $s0, $t1, equal
    addi $s1, $zero, 99
equal:
    jal  linked
    addi $s1, $zero, 88
linked:
    ori  $s2, $zero, 0xffff
    andi $s3, $s2, 0xff
    j    done
    addi $s1, $zero, 77
done:
