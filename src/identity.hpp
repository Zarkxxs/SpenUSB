#pragma once
#include <windows.h>
#include <bcrypt.h>
#include "hardware.hpp"

// Only the local profile key survives discovery. Keep serials out of subprocess arguments.
inline std::string profileKey(const std::string& serial){
    unsigned char hash[32];
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)
        throw std::runtime_error("Profile hashing unavailable");
    BCRYPT_HASH_HANDLE ctx{};
    auto result=BCryptCreateHash(alg,&ctx,nullptr,0,nullptr,0,0);
    if(result>=0)result=BCryptHashData(ctx,(PUCHAR)serial.data(),ULONG(serial.size()),0);
    if(result>=0)result=BCryptFinishHash(ctx,hash,sizeof hash,0);
    if(ctx)BCryptDestroyHash(ctx);
    BCryptCloseAlgorithmProvider(alg,0);
    if(result<0)throw std::runtime_error("Profile hash failure");
    const char* hex="0123456789abcdef";
    std::string key;
    for(int i=0;i<16;i++){key+=hex[hash[i]>>4];key+=hex[hash[i]&15];}
    return key;
}
struct Target {std::string selector,key;};
inline Target identify(std::string serial,const std::string& listing){
    serial=trim(serial);
    if(!std::regex_match(serial,std::regex("[A-Za-z0-9._-]{3,128}"))||serial=="unknown"||serial=="0123456789ABCDEF")
        throw std::runtime_error("Connect one authorized USB tablet");
    std::istringstream lines(listing);
    std::string line;
    Target t;
    while(std::getline(lines,line)){
        std::istringstream fields(line);
        std::string id,state,token;
        if(!(fields>>id>>state)||id!=serial||state!="device")continue;
        while(fields>>token){
            if(!std::regex_match(token,std::regex("transport_id:[0-9]{1,16}")))continue;
            if(!t.selector.empty())throw std::runtime_error("Ambiguous ADB transport");
            t={"-t "+token.substr(13),profileKey(serial)};
        }
    }
    if(t.selector.empty())throw std::runtime_error("Update ADB and authorize one USB tablet");
    return t;
}
