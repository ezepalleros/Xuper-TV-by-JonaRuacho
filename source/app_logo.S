    .section .rodata
    .balign 4
    .global xuper_app_logo
xuper_app_logo:
    .incbin "icon.jpg"
.Llogo_end:
    .balign 4
    .global xuper_app_logo_size
xuper_app_logo_size:
    .long .Llogo_end - xuper_app_logo
