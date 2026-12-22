package com.epicgames.unreal;

import android.util.Log;

import com.android.billingclient.api.AcknowledgePurchaseParams;
import com.android.billingclient.api.BillingClient;
import com.android.billingclient.api.BillingClient.BillingResponseCode;
import com.android.billingclient.api.BillingClientStateListener;
import com.android.billingclient.api.BillingFlowParams;
import com.android.billingclient.api.BillingResult;
import com.android.billingclient.api.PendingPurchasesParams;
import com.android.billingclient.api.ProductDetails;
import com.android.billingclient.api.Purchase;
import com.android.billingclient.api.QueryProductDetailsParams;
import com.android.billingclient.api.QueryPurchasesParams;

import java.util.Collections;
import java.util.List;

/**
 * One permanent product ("the full game") sold through Google Play: asks for its price and whether it is owned, opens
 * the payment window and confirms the purchase to Google (unconfirmed ones are refunded after 3 days). Everything runs
 * on the UI thread; the game hears about it through GameActivity.nativeOnStoreNews.
 */
public final class BillingHelper
{
	private static final String TAG = "GunsBilling";
	private static final int UNKNOWN = -1;

	private static BillingClient client;
	private static GameActivity activity;
	private static String productId;
	private static ProductDetails details;
	private static boolean connecting;
	/** BUY was tapped before the product was known: open the window as soon as it is. */
	private static boolean buyWhenReady;

	private BillingHelper() {}

	public static void start(final GameActivity inActivity, final String inProductId)
	{
		inActivity.runOnUiThread(new Runnable()
		{
			@Override
			public void run()
			{
				activity = inActivity;
				productId = inProductId;
				refresh();
			}
		});
	}

	public static void buy(final GameActivity inActivity, final String inProductId)
	{
		inActivity.runOnUiThread(new Runnable()
		{
			@Override
			public void run()
			{
				activity = inActivity;
				productId = inProductId;
				if (client != null && client.isReady() && details != null)
				{
					launch();
				}
				else
				{
					buyWhenReady = true;
					refresh();
				}
			}
		});
	}

	private static void news(int owned, String price, String message)
	{
		activity.nativeOnStoreNews(owned, price, message);
	}

	private static void onUi(Runnable r)
	{
		activity.runOnUiThread(r);
	}

	/** Tells the player only if they are trying to buy (no message at every start without internet). */
	private static void failed(String why, BillingResult result)
	{
		Log.w(TAG, why + ": " + result.getResponseCode() + " " + result.getDebugMessage());
		if (buyWhenReady)
		{
			buyWhenReady = false;
			news(UNKNOWN, "", "Google Play is not available now. Try again later.");
		}
	}

	private static void refresh()
	{
		if (client == null)
		{
			client = BillingClient.newBuilder(activity.getApplicationContext())
				.setListener((result, purchases) -> onUi(() -> onPurchases(result, purchases)))
				.enablePendingPurchases(PendingPurchasesParams.newBuilder().enableOneTimeProducts().build())
				.enableAutoServiceReconnection()
				.build();
		}
		if (client.isReady())
		{
			queryOwned();
			queryDetails();
			return;
		}
		if (connecting)
		{
			return;
		}
		connecting = true;
		client.startConnection(new BillingClientStateListener()
		{
			@Override
			public void onBillingSetupFinished(final BillingResult result)
			{
				onUi(() ->
				{
					connecting = false;
					if (result.getResponseCode() != BillingResponseCode.OK)
					{
						failed("connect", result);
						return;
					}
					queryOwned();
					queryDetails();
				});
			}

			@Override
			public void onBillingServiceDisconnected()
			{
				onUi(() -> connecting = false);
			}
		});
	}

	private static void queryOwned()
	{
		client.queryPurchasesAsync(QueryPurchasesParams.newBuilder().setProductType(BillingClient.ProductType.INAPP).build(),
			(result, purchases) -> onUi(() ->
			{
				if (result.getResponseCode() != BillingResponseCode.OK)
				{
					Log.w(TAG, "purchases: " + result.getDebugMessage());
					return; // not known: the game keeps what it knew
				}
				boolean owned = false;
				for (Purchase p : purchases)
				{
					owned |= accept(p);
				}
				news(owned ? 1 : 0, "", "");
			}));
	}

	private static void queryDetails()
	{
		final QueryProductDetailsParams params = QueryProductDetailsParams.newBuilder()
			.setProductList(Collections.singletonList(QueryProductDetailsParams.Product.newBuilder()
				.setProductId(productId).setProductType(BillingClient.ProductType.INAPP).build()))
			.build();
		client.queryProductDetailsAsync(params, (result, found) -> onUi(() ->
		{
			if (result.getResponseCode() != BillingResponseCode.OK || found.getProductDetailsList().isEmpty())
			{
				failed("product " + productId, result);
				return;
			}
			details = found.getProductDetailsList().get(0);
			final ProductDetails.OneTimePurchaseOfferDetails offer = offer();
			if (offer != null)
			{
				news(UNKNOWN, offer.getFormattedPrice(), "");
			}
			if (buyWhenReady)
			{
				launch();
			}
		}));
	}

	private static ProductDetails.OneTimePurchaseOfferDetails offer()
	{
		final List<ProductDetails.OneTimePurchaseOfferDetails> offers = details.getOneTimePurchaseOfferDetailsList();
		return offers != null && !offers.isEmpty() ? offers.get(0) : details.getOneTimePurchaseOfferDetails();
	}

	private static void launch()
	{
		buyWhenReady = false;
		final BillingFlowParams.ProductDetailsParams.Builder product = BillingFlowParams.ProductDetailsParams.newBuilder().setProductDetails(details);
		final ProductDetails.OneTimePurchaseOfferDetails offer = offer();
		if (offer != null && offer.getOfferToken() != null)
		{
			product.setOfferToken(offer.getOfferToken());
		}
		final BillingResult result = client.launchBillingFlow(activity,
			BillingFlowParams.newBuilder().setProductDetailsParamsList(Collections.singletonList(product.build())).build());
		if (result.getResponseCode() != BillingResponseCode.OK)
		{
			onPurchases(result, null);
		}
	}

	/** The answer of the payment window (also purchases finished later, outside the game). */
	private static void onPurchases(BillingResult result, List<Purchase> purchases)
	{
		switch (result.getResponseCode())
		{
		case BillingResponseCode.OK:
			boolean owned = false;
			boolean pending = false;
			if (purchases != null)
			{
				for (Purchase p : purchases)
				{
					owned |= accept(p);
					pending |= p.getProducts().contains(productId) && p.getPurchaseState() == Purchase.PurchaseState.PENDING;
				}
			}
			if (owned)
			{
				news(1, "", "Thank you! The full game is unlocked.");
			}
			else if (pending)
			{
				news(UNKNOWN, "", "The payment is not finished yet. The game unlocks when it is.");
			}
			break;
		case BillingResponseCode.USER_CANCELED:
			break;
		case BillingResponseCode.ITEM_ALREADY_OWNED:
			queryOwned();
			break;
		default:
			Log.w(TAG, "buy: " + result.getResponseCode() + " " + result.getDebugMessage());
			news(UNKNOWN, "", "The payment did not go through. Nothing was unlocked.");
			break;
		}
	}

	/** True if this purchase is the paid full game; confirms it to Google when that wasn't done yet. */
	private static boolean accept(Purchase p)
	{
		if (!p.getProducts().contains(productId) || p.getPurchaseState() != Purchase.PurchaseState.PURCHASED)
		{
			return false;
		}
		if (!p.isAcknowledged())
		{
			client.acknowledgePurchase(AcknowledgePurchaseParams.newBuilder().setPurchaseToken(p.getPurchaseToken()).build(),
				result ->
				{
					if (result.getResponseCode() != BillingResponseCode.OK)
					{
						Log.w(TAG, "confirm: " + result.getDebugMessage()); // tried again at the next start
					}
				});
		}
		return true;
	}
}
