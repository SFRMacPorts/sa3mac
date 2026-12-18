#ifndef INC_GAME_SA3_CODE_3_H
#define INC_GAME_SA3_CODE_3_H

// TODO: Names!
typedef enum {
    LINK_ERROR_VARIANT_0,
    LINK_ERROR_VARIANT_1,
    LINK_ERROR_VARIANT_2,
    LINK_ERROR_VARIANT_3,
} LinkErrorCode;

void ConnectionStatus_Create(u8 errorCode);

#endif // INC_GAME_SA3_CODE_3_H
