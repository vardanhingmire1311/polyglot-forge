package com.acme.erp;

public final class OrderRules {
    private OrderRules() {}

    public static int lineTotal(int quantity, int unitPrice) {
        if (quantity < 0 || unitPrice < 0) {
            throw new IllegalArgumentException("negative");
        }
        return quantity * unitPrice;
    }

    public static boolean canCancel(String status) {
        return "NEW".equals(status) || "PAID".equals(status);
    }
}
