use stock::{longer, Item, Stock, StockError};

fn item(name: &str, quantity: u32, cents: u64) -> Item {
    Item { name: name.to_string(), quantity, cents }
}

#[test]
fn add_sums_and_new_price_wins() {
    let mut s = Stock::new();
    assert_eq!(s.add(item("bolt", 10, 5)), 10);
    assert_eq!(s.add(item("bolt", 5, 7)), 15);
    assert_eq!(s.take("bolt", 2), Ok(14));
}

#[test]
fn take_errors_change_nothing() {
    let mut s = Stock::new();
    s.add(item("nut", 3, 2));
    assert_eq!(s.take("nut", 4), Err(StockError::NotEnough(3)));
    assert_eq!(s.take("gear", 1), Err(StockError::Unknown("gear".to_string())));
    assert_eq!(s.take("nut", 3), Ok(6));
    assert!(s.names().is_empty());
    assert_eq!(s.take("nut", 1), Err(StockError::Unknown("nut".to_string())));
}

#[test]
fn most_valuable_and_ties() {
    let mut s = Stock::new();
    assert!(s.most_valuable().is_none());
    for name in ["d", "b", "c", "a"] {
        s.add(item(name, 2, 10));
    }
    assert_eq!(s.most_valuable().unwrap().name, "a");
    s.add(item("z", 1, 5_000_000_000));
    assert_eq!(s.most_valuable().unwrap().name, "z");
}

#[test]
fn names_are_sorted() {
    let mut s = Stock::new();
    for name in ["pear", "apple", "fig"] {
        s.add(item(name, 1, 1));
    }
    assert_eq!(s.names(), vec!["apple", "fig", "pear"]);
}

#[test]
fn longer_name() {
    assert_eq!(longer("ab", "abc"), "abc");
    assert_eq!(longer("xy", "ab"), "xy");
}
