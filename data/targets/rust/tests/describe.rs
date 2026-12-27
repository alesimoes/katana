use std::os::raw::c_char;

#[test]
fn starts_with_hello() {
    assert!(platform::describe().starts_with("hello from "));
}

#[test]
fn c_interface_writes_the_same_text() {
    let mut buf = [0u8; 64];
    let n = unsafe { platform::platform_describe(buf.as_mut_ptr().cast::<c_char>(), buf.len()) };
    assert_eq!(&buf[..n], platform::describe().as_bytes());
    assert_eq!(buf[n], 0);
}

#[test]
fn a_small_buffer_returns_zero() {
    let mut buf = [0u8; 4];
    let n = unsafe { platform::platform_describe(buf.as_mut_ptr().cast::<c_char>(), buf.len()) };
    assert_eq!(n, 0);
}
