#ifndef CARDINFO_H
#define CARDINFO_H

#define CARDINFO_RPC_ID   0x5054434d
#define CARDINFO_STATUS   1
#define CARDINFO_RETEST   2

enum { CARD_CHECKING, CARD_NONE, CARD_PS1, CARD_PS2, CARD_BAD };
enum { MG_NO, MG_AUTH_ONLY, MG_UNCLEAR, MG_YES };

typedef struct {
    int state;
    unsigned int page_size, pages, block_pages, flags;
    int magicgate;
    int readable;
    int formatted;
    unsigned int fs_pages;
} CardInfo;

typedef struct { CardInfo slot[2]; } CardStatus;
#endif
