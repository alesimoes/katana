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
        match self.items.get_mut(&item.name) {
            Some(old) => {
                old.quantity += item.quantity;
                old.cents = item.cents;
                old.quantity
            }
            None => {
                let quantity = item.quantity;
                self.items.insert(item.name.clone(), item);
                quantity
            }
        }
    }

    /// Takes `quantity` out of the stock and returns the price of what was taken, in cents.
    /// On an error nothing changes. An item that reaches zero leaves the stock.
    pub fn take(&mut self, name: &str, quantity: u32) -> Result<u64, StockError> {
        let item = match self.items.get_mut(name) {
            Some(item) => item,
            None => return Err(StockError::Unknown(name.to_string())),
        };
        if item.quantity < quantity {
            return Err(StockError::NotEnough(item.quantity));
        }
        item.quantity -= quantity;
        let price = item.cents * u64::from(quantity);
        let empty = item.quantity == 0;
        if empty {
            self.items.remove(name);
        }
        Ok(price)
    }

    /// The item whose total value (quantity times price) is the largest; on a tie, the first name in alphabetical order.
    pub fn most_valuable(&self) -> Option<&Item> {
        let mut best: Option<&Item> = None;
        for item in self.items.values() {
            let value = u64::from(item.quantity) * item.cents;
            let better = match best {
                None => true,
                Some(b) => {
                    let top = u64::from(b.quantity) * b.cents;
                    value > top || (value == top && item.name < b.name)
                }
            };
            if better {
                best = Some(item);
            }
        }
        best
    }

    /// All names in alphabetical order.
    pub fn names(&self) -> Vec<&str> {
        let mut names: Vec<&str> = self.items.keys().map(|n| n.as_str()).collect();
        names.sort();
        names
    }
}

/// The longer of two names; the first one when they have the same length.
pub fn longer<'a>(a: &'a str, b: &'a str) -> &'a str {
    if b.len() > a.len() {
        b
    } else {
        a
    }
}
