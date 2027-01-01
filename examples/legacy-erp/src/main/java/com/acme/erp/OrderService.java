package com.acme.erp;

import javax.ejb.Stateless;

@Stateless
public class OrderService {
    public int lineTotal(int quantity, int unitPrice) {
        return OrderRules.lineTotal(quantity, unitPrice);
    }

    public boolean canCancel(String status) {
        return OrderRules.canCancel(status);
    }
}
