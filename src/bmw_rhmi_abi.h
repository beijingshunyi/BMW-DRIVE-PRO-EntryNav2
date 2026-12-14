/* bmw_rhmi_abi.h — Verified HU_ENTRYNAV2 Q2051B1R (Build 51) RHMI PluginApp ABI.
 *
 * Verified against target vehicle libraries (exact MD5 match with EntryNav-Apps q2051b1r):
 *   - libAppFramework.A.so  MD5: dc4bb1feb7ec85d629884e9adb0e1b6e
 *   - libCoreFramework.A.so MD5: ee1a0a3c3a318df8a1f26a6572746d19
 *
 * Zero libstdc++ dependency: compiles cleanly with -nostdinc -nostdlib -fno-exceptions -fno-rtti
 * on arm-linux-gnueabihf-g++ without CXX11 ABI mangling or operator delete hazards.
 */
#ifndef BMW_RHMI_ABI_H
#define BMW_RHMI_ABI_H

#include <stddef.h>
#include <stdint.h>

namespace bmw {

class IDispatcher;
class Bundle;

enum RHMIInterfaceVersion {
    RHMI_INTERFACE_VERSION_1 = 1
};

template <typename T>
class BasicString {
public:
    BasicString(const T *s);
    BasicString(const BasicString &other);
    ~BasicString();
    const T *raw() const { return m_data; }
private:
    T *m_data;
};

/* Parcel: 20 bytes, 4-byte aligned. Real ctor/dtor linked from libCoreFramework.A.so. */
class Parcel {
    unsigned int m_raw[5];
public:
    Parcel();
    ~Parcel();
    bool readInt32(int &out) const;
    bool readUInt32(unsigned int &out) const;
    bool readBool(bool &out) const;
    void writeUInt32(unsigned int value);
private:
    Parcel(const Parcel &);
    Parcel &operator=(const Parcel &);
};

/* Message: 80 bytes, 8-byte aligned. Real ctor/dtor linked from libCoreFramework.A.so. */
class Message {
    union {
        uint64_t alignment;
        unsigned char storage[80];
    } m_opaque;
public:
    Message(unsigned int id, const Parcel &data);
    Message(const Message &other);
    ~Message();
private:
    Message &operator=(const Message &);
};

/* Image: copies raw PNG bytes into internal BufferStream.
 * Real layout: +0 BasicString<char> (4B), +4 BufferStream (24B), +28 flags -> reserve 32B.
 * Note: ~Image() is NOT exported on EntryNav2; destroy manually via destroy_bmw_image(). */
class Image {
    unsigned char m_raw[32];
public:
    Image(const unsigned char *data, unsigned int size);
private:
    Image(const Image &);
    Image &operator=(const Image &);
};

template <typename R, typename A1, typename A2, typename A3, typename A4>
struct Delegate {
    void *object;
    R (*stub)(void *object, A1 a1);
};

typedef Delegate<bool, const Parcel &, void, void, void>                 ActionDelegate;
typedef Delegate<bool, const BasicString<unsigned short> &, void, void, void> CdsDelegate;

const size_t kPluginAppStorage = 0x400;

class PluginApp {
public:
    PluginApp(IDispatcher &dispatcher, BasicString<char> name,
              unsigned int major, unsigned int minor,
              RHMIInterfaceVersion rhmi, const Bundle &params, const Bundle &config);

    void updateModel(unsigned int modelId, const BasicString<char> &text);
    void updateModel(unsigned int modelId, const BasicString<unsigned short> &text);
    void updateModel(unsigned int modelId, const Image &image);

    void addHandler(unsigned int actionId, const ActionDelegate &handler);
    void addHandler(unsigned int stateId, unsigned int eventId, const ActionDelegate &handler);
    void removeHandler(unsigned int actionId);
    void removeHandler(unsigned int stateId, unsigned int eventId);

    void triggerEvent(unsigned int eventId);

    void cdsAddPropertyChangedEventHandler(BasicString<char> &name, unsigned int intervalMs,
                                           const CdsDelegate &handler);
    void cdsRemovePropertyChangedEventHandler(BasicString<char> &name);

    bool invokeDataUpdate(unsigned int key, const Parcel &data);
    bool onInit();
    bool onFinalize();
    bool onError(unsigned int code, const BasicString<char> &text);

private:
    unsigned char m_storage[kPluginAppStorage];
};

} /* namespace bmw */

extern "C" {
void _ZN3bmw9PluginAppD1Ev(void *self);
void _ZN3bmw12BufferStreamD1Ev(void *self);
void _ZN3bmw11BasicStringIcED1Ev(void *self);
}

namespace dp_rhmi {

/* Verified primary vtable slots of _ZTVN3bmw9PluginAppE on Q2051B1R (34 slots, 0..33) */
enum {
    kSlotPostMessageDelay = 9,
    kSlotInvokeDataUpdate = 19,
    kSlotOnError          = 21,
    kSlotOnInit           = 22,
    kSlotOnFinalize       = 23,
    kVtblSlots            = 34
};

inline void post_delayed_msg(bmw::PluginApp *app, const bmw::Message &msg, unsigned int delay_ms)
{
    typedef void (*PostFn)(bmw::PluginApp *, const bmw::Message &, unsigned int);
    void **vtbl = *reinterpret_cast<void ***>(app);
    PostFn fn = reinterpret_cast<PostFn>(vtbl[kSlotPostMessageDelay]);
    fn(app, msg, delay_ms);
}

inline void destroy_bmw_image(bmw::Image *img)
{
    unsigned char *raw = reinterpret_cast<unsigned char *>(img);
    _ZN3bmw12BufferStreamD1Ev(raw + 4);
    _ZN3bmw11BasicStringIcED1Ev(raw + 0);
}

} /* namespace dp_rhmi */

extern "C" {
struct PluginAppInfo {
    uint16_t versionMajor;
    uint16_t versionMinor;
    const char *name;
    const char *vendor;
    uint32_t rhmiInterfaceVersion;
    bmw::PluginApp *(*create)(bmw::IDispatcher &dispatcher, const char *name,
                              const bmw::Bundle &params, const bmw::Bundle &config);
    void (*destroy)(void *app);
};
}

#if defined(__arm__)
typedef char dp_check_ptr_size[(sizeof(void *) == 4) ? 1 : -1];
typedef char dp_check_info_size[(sizeof(PluginAppInfo) == 24) ? 1 : -1];
typedef char dp_check_str_c_size[(sizeof(bmw::BasicString<char>) == 4) ? 1 : -1];
typedef char dp_check_str_u16_size[(sizeof(bmw::BasicString<unsigned short>) == 4) ? 1 : -1];
typedef char dp_check_parcel_size[(sizeof(bmw::Parcel) == 20) ? 1 : -1];
typedef char dp_check_msg_size[(sizeof(bmw::Message) == 80) ? 1 : -1];
typedef char dp_check_img_size[(sizeof(bmw::Image) == 32) ? 1 : -1];
typedef char dp_check_act_del_size[(sizeof(bmw::ActionDelegate) == 8) ? 1 : -1];
typedef char dp_check_cds_del_size[(sizeof(bmw::CdsDelegate) == 8) ? 1 : -1];
#endif

#endif /* BMW_RHMI_ABI_H */
