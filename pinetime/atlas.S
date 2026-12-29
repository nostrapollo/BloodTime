.section .rodata.bloodtime_atlas_data,"a",%progbits
.balign 4
.global bloodtime_atlas_data
.type bloodtime_atlas_data,%object
bloodtime_atlas_data:
.incbin "build/atlas.bin"
.size bloodtime_atlas_data, . - bloodtime_atlas_data
