function slug(text, limit = 40) {
  return text.replace(/[A-Z]/g, (c) => c.toLowerCase()).replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "").slice(0, limit).replace(/-$/, "");
}

module.exports = { slug };
