    .section .rodata.nano3d_audio,"a",%progbits

    .macro sample name, file
    .balign 4
    .global \name, \name\()End
\name:
    .incbin "\file"
\name\()End:
    @ Keep FIFO DMA within the asset until the next VBlank can service it.
    .space 1024
    .endm

    sample audioMusic, assets/audio/music.pcm
    sample audioNavigate, assets/audio/navigate.pcm
    sample audioConfirm, assets/audio/confirm.pcm
    sample audioBack, assets/audio/back.pcm
    sample audioReject, assets/audio/reject.pcm
