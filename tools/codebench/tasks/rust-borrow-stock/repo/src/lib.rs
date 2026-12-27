use std::collections::HashMap;

#[derive(Debug, Clone, PartialEq)]
pub struct Item {
    pub name: String,
    pub quantity: u32,
    pub cents: u64,
}

#[derive(Debug, PartialEq)]
pub enum StockError {
    /// there is no item with this name
    Unknown(String),
    /// the item exists but there is less of it than asked: how many there are
    NotEnough(u32),
}

#[derive(Default)]
pub struct Stock {
    items: HashMap<String, Item>,
}

impl Stock {
    pub fn new() -> Stock {
        Stock::default()
    }

    /// Adds an item. When the name already exists the quantities are summed and the new price wins.
    /// Returns the quantity in stock after the call.
    pub fn add(&mut self, item: Item) -> u32 {
        self.items.insert(item.name, item);
        self.items[&item.name].quantity
    }

    /// Takes `quantity` out of the stock and returns the price of what was taken, in cents.
    /// On an error nothing changes. An item that reaches zero leaves the stock.
    pub fn take(&mut self, name: &str, quantity: u32) -> Result<u64, StockError> {
        let item = self.items.get(name).ok_or(StockError::Unknown(name))?;
        if item.quantity < quantity {
            return Err(StockError::NotEnough(item.quantity));
        }
        item.quantity -= quantity;
        if item.quantity == 0 {
            self.items.remove(name);
        }
        Ok(item.cents * quantity)
    }

    /// The item whose total value (quantity times price) is the largest; on a tie, the first name in alphabetical order.
    pub fn most_valuable(&self) -> Option<&Item> {
        let mut best = None;
        for item in self.items.values() {
            if item.quantity as u64 * item.cents > best.quantity as u64 * best.cents {
                best = Some(item);
            }
        }
        best
    }

    /// All names in alphabetical order.
    pub fn names(&self) -> Vec<&str> {
        let names: Vec<String> = self.items.keys().cloned().collect();
        names.sort();
        names.iter().map(|n| n.as_str()).collect()
    }
}

/// The longer of two names; the first one when they have the same length.
pub fn longer(a: &str, b: &str) -> &str {
    if b.len() > a.len() {
        b
    } else {
        a
    }
}
