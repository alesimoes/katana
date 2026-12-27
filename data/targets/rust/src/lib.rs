use std::os::raw::c_char;

/// "hello from SYSTEM PROCESSOR"
pub fn describe() -> String {
    let processor = match std::env::consts::ARCH {
        "aarch64" => "arm64",
        "arm" => "armv7",
        other => other,
    };
    format!("hello from {} {}", std::env::consts::OS, processor)
}

/// The same text for C callers (the Android and iOS shells). Returns the length written, 0 when it does not fit.
///
/// # Safety
/// `buf` must be valid for writes of `size` bytes.
#[no_mangle]
pub unsafe extern "C" fn platform_describe(buf: *mut c_char, size: usize) -> usize {
    let text = describe();
    if buf.is_null() || text.len() + 1 > size {
        return 0;
    }
    std::ptr::copy_nonoverlapping(text.as_ptr(), buf.cast::<u8>(), text.len());
    *buf.add(text.len()) = 0;
    text.len()
}
