#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mbedtls/ecdsa.h>
#include <mbedtls/sha256.h>
#include <mbedtls/platform_util.h>
#include <esp_random.h>
#include <nvs.h>

namespace ota {
inline int randomBytes(void *, unsigned char *out, size_t size) {
    esp_fill_random(out,size);
    return 0;
}
inline void hex(const uint8_t *bytes, size_t count, char *out) {
    const char digits[]="0123456789abcdef";
    for (size_t i=0;i<count;i++) {
        *out++=digits[bytes[i]>>4];
        *out++=digits[bytes[i]&15];
    }
    *out=0;
}

// Only generate on first use, with the Wi-Fi radio running. The fl_store
// namespace survives normal A/B updates and is wiped by factory reset.
inline bool readKey(mbedtls_ecp_group &curve, mbedtls_mpi &d) {
    nvs_handle_t handle;
    if(nvs_open("fl_store",NVS_READWRITE,&handle)!=ESP_OK)return false;
    uint8_t bytes[32]{};
    size_t n=sizeof(bytes);
    esp_err_t result=nvs_get_blob(handle,"ota_p256",bytes,&n);
    bool ok;
    if(result==ESP_ERR_NVS_NOT_FOUND){
        ok=!mbedtls_ecp_gen_privkey(&curve,&d,randomBytes,nullptr) &&
           !mbedtls_mpi_write_binary(&d,bytes,sizeof(bytes)) &&
           nvs_set_blob(handle,"ota_p256",bytes,sizeof(bytes))==ESP_OK &&
           nvs_commit(handle)==ESP_OK;
    } else {
        ok=result==ESP_OK && n==sizeof(bytes) && !mbedtls_mpi_read_binary(&d,bytes,n) &&
           !mbedtls_ecp_check_privkey(&curve,&d);
    }
    mbedtls_platform_zeroize(bytes,sizeof(bytes));
    nvs_close(handle);
    return ok;
}

struct Proof {
    char key[131], nonce[25], timestamp[16], signature[129], id[25];
};

inline bool signRequest(const char *path, uint32_t epoch, Proof &out) {
    mbedtls_ecp_group curve;
    mbedtls_ecp_point q;
    mbedtls_mpi d,r,s;
    mbedtls_ecp_group_init(&curve);mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&d);mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    uint8_t pub[65],hash[32],sig[64],nonce[12];
    size_t length=0;
    esp_fill_random(nonce,sizeof(nonce));
    hex(nonce,sizeof(nonce),out.nonce);
    snprintf(out.timestamp,sizeof(out.timestamp),"%lu",(unsigned long)epoch);
    char message[196];
    int n=snprintf(message,sizeof(message),"FRESLEST-OTA-2\nGET\n%s\n%s\n%s",path,out.timestamp,out.nonce);
    bool ok=n>0 && size_t(n)<sizeof(message) &&
        !mbedtls_ecp_group_load(&curve,MBEDTLS_ECP_DP_SECP256R1) && readKey(curve,d) &&
        !mbedtls_ecp_mul(&curve,&q,&d,&curve.G,randomBytes,nullptr) &&
        !mbedtls_ecp_point_write_binary(&curve,&q,MBEDTLS_ECP_PF_UNCOMPRESSED,&length,pub,sizeof(pub)) &&
        length==sizeof(pub) && !mbedtls_sha256(pub,sizeof(pub),hash,0);
    if(ok){
        hex(pub,sizeof(pub),out.key);
        hex(hash,12,out.id);
        ok=!mbedtls_sha256(reinterpret_cast<const uint8_t *>(message),n,hash,0) &&
           !mbedtls_ecdsa_sign(&curve,&r,&s,&d,hash,sizeof(hash),randomBytes,nullptr) &&
           !mbedtls_mpi_write_binary(&r,sig,32) && !mbedtls_mpi_write_binary(&s,sig+32,32);
        if(ok)hex(sig,sizeof(sig),out.signature);
    }
    mbedtls_mpi_free(&d);mbedtls_mpi_free(&r);mbedtls_mpi_free(&s);
    mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&curve);
    return ok;
}
}
