class BillingError(Exception):
    """base error of the package"""


class UnknownProduct(BillingError):
    pass


class UnknownRegion(BillingError):
    pass


class InvalidOrder(BillingError):
    pass


class ReconcileError(BillingError):
    pass
